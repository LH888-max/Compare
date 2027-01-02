#!/usr/bin/env python3
"""Resumable multi-range downloader and streaming extractor for _real_samples/ (stdlib only)."""

from __future__ import annotations

import argparse
import bz2
import concurrent.futures
import gzip
import os
import shutil
import sys
import tarfile
import time
import urllib.error
import urllib.request
import zipfile
from pathlib import Path

USER_AGENT = "CompareRealSamplesFetcher/1.0 (curl/8.5)"


def probe_url(url: str, timeout: int = 20) -> tuple[int | None, bool]:
    req = urllib.request.Request(url, method="HEAD", headers={"User-Agent": USER_AGENT})
    size: int | None = None
    accepts_ranges = False
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            cl = resp.headers.get("Content-Length")
            ar = (resp.headers.get("Accept-Ranges") or "").lower()
            size = int(cl) if cl and cl.isdigit() else None
            accepts_ranges = ("bytes" in ar)
    except Exception:
        pass
    if size is not None and accepts_ranges:
        return size, True
    # Fallback: 1-byte Range GET unlocks multi-range on CDNs (e.g. ModelScope/OSS) that omit HEAD Content-Length.
    try:
        req2 = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Range": "bytes=0-0"})
        with urllib.request.urlopen(req2, timeout=timeout) as resp:
            status = getattr(resp, "status", 200)
            cr = resp.headers.get("Content-Range") or ""
            if status == 206 and "/" in cr:
                total_str = cr.rsplit("/", 1)[-1].strip()
                if total_str.isdigit():
                    return int(total_str), True
            cl = resp.headers.get("Content-Length")
            if size is None and cl and cl.isdigit():
                size = int(cl)
    except Exception:
        pass
    return size, accepts_ranges


def download_single(url: str, dest: Path, expected_size: int | None) -> int:
    import subprocess

    dest.parent.mkdir(parents=True, exist_ok=True)
    part = dest.with_suffix(dest.suffix + ".part")
    existing = part.stat().st_size if part.exists() else 0
    if expected_size and existing == expected_size:
        part.replace(dest)
        return existing

    curl_exe = shutil.which("curl.exe") or shutil.which("curl")
    if curl_exe:
        last_rc = 1
        for attempt in range(1, 9):
            before = part.stat().st_size if part.exists() else 0
            cmd = [
                curl_exe, "-fL", "--silent", "--show-error",
                "--ssl-no-revoke",
                "--connect-timeout", "30",
                "--retry", "5", "--retry-delay", "3",
                "-A", USER_AGENT,
                "-C", "-",
                "-o", str(part),
                url,
            ]
            last_rc = subprocess.run(cmd).returncode
            now = part.stat().st_size if part.exists() else 0
            if last_rc == 0 and now > 0 and (expected_size is None or now >= expected_size):
                part.replace(dest)
                return now
            if now > before:
                continue
            time.sleep(3 * attempt)
        raise RuntimeError(
            f"curl download incomplete (rc={last_rc}) for {url}: got {part.stat().st_size if part.exists() else 0} of {expected_size}"
        )

    failures = 0
    while failures < 8:
        existing = part.stat().st_size if part.exists() else 0
        before = existing
        headers = {"User-Agent": USER_AGENT}
        if existing > 0:
            headers["Range"] = f"bytes={existing}-"
        req = urllib.request.Request(url, headers=headers)
        try:
            with urllib.request.urlopen(req, timeout=60) as resp:
                status = getattr(resp, "status", 200)
                mode = "ab" if (existing > 0 and status == 206) else "wb"
                if mode == "wb":
                    existing = 0
                with part.open(mode) as fh:
                    while True:
                        chunk = resp.read(1024 * 1024)
                        if not chunk:
                            break
                        fh.write(chunk)
                        existing += len(chunk)
            if expected_size is None or existing >= expected_size:
                part.replace(dest)
                return existing
            if existing > before:
                failures = 0
                time.sleep(1)
                continue
            failures += 1
            time.sleep(2 * failures)
        except urllib.error.HTTPError as exc:
            if exc.code == 416 and expected_size and existing >= expected_size:
                part.replace(dest)
                return existing
            failures += 1
            if failures >= 8:
                raise
            wait_s = 6 * failures if exc.code == 429 else 2 * failures
            time.sleep(wait_s)
        except Exception:
            if part.exists() and part.stat().st_size > before:
                failures = 0
                time.sleep(1)
                continue
            failures += 1
            if failures >= 8:
                raise
            time.sleep(2 * failures)
    raise RuntimeError(f"Download incomplete for {url}: got {existing} of {expected_size}")


def download_multi_range(url: str, dest: Path, total_size: int, connections: int) -> int:
    """In-place offset-segmented concurrent downloader: uses 1x disk space (zero merge copy) and resumable state."""
    import json
    import threading

    dest.parent.mkdir(parents=True, exist_ok=True)
    part = dest.with_suffix(dest.suffix + ".part")
    state_path = dest.with_suffix(dest.suffix + ".ranges.json")
    chunk_size = (total_size + connections - 1) // connections
    ranges = []
    for idx in range(connections):
        start = idx * chunk_size
        end = min(total_size - 1, (idx + 1) * chunk_size - 1)
        if start <= end:
            ranges.append((idx, start, end))

    state: dict[str, int] = {}
    if part.exists() and part.stat().st_size == total_size and state_path.exists():
        try:
            loaded = json.loads(state_path.read_text(encoding="utf-8"))
            if loaded.get("total_size") == total_size and loaded.get("connections") == connections:
                state = {str(k): int(v) for k, v in loaded.get("done", {}).items()}
        except Exception:
            state = {}

    if not state:
        # Allocate exact target size once so concurrent writers never expand or double disk usage.
        with part.open("wb") as fh:
            if total_size > 0:
                fh.seek(total_size - 1)
                fh.write(b"\x00")
        state = {str(idx): 0 for idx, _, _ in ranges}
        state_path.write_text(
            json.dumps({"total_size": total_size, "connections": connections, "done": state}),
            encoding="utf-8",
        )

    state_lock = threading.Lock()
    t_start = time.time()
    initial_done = sum(state.values())
    last_log_t = [t_start]
    max_failures = 30 if total_size >= 10 * 1024 * 1024 * 1024 else 12

    def save_progress(idx: int, have: int) -> None:
        with state_lock:
            state[str(idx)] = have
            tmp_s = state_path.with_suffix(".tmp")
            tmp_s.write_text(
                json.dumps({"total_size": total_size, "connections": connections, "done": state}),
                encoding="utf-8",
            )
            tmp_s.replace(state_path)
            now_t = time.time()
            if total_size >= 512 * 1024 * 1024 and (now_t - last_log_t[0]) >= 15.0:
                done_bytes = sum(state.values())
                elapsed = max(0.001, now_t - t_start)
                speed_mib = ((done_bytes - initial_done) / 1048576.0) / elapsed
                pct = (done_bytes * 100.0) / max(1, total_size)
                print(
                    f"[PROG] {dest.name}: {done_bytes / 1073741824:.2f}/{total_size / 1073741824:.2f} GiB ({pct:.1f}%) @ {speed_mib:.1f} MiB/s",
                    flush=True,
                )
                last_log_t[0] = now_t

    def fetch_slice(item: tuple[int, int, int]) -> None:
        idx, start, end = item
        want = end - start + 1
        failures = 0
        while failures < max_failures:
            with state_lock:
                have = state.get(str(idx), 0)
            if have >= want:
                return
            before = have
            cur_start = start + have
            req = urllib.request.Request(
                url,
                headers={"User-Agent": USER_AGENT, "Range": f"bytes={cur_start}-{end}"},
            )
            try:
                with urllib.request.urlopen(req, timeout=60) as resp:
                    if getattr(resp, "status", 200) != 206:
                        raise RuntimeError(f"Range not honored (status={getattr(resp, 'status', 0)})")
                    with part.open("r+b") as fh:
                        fh.seek(cur_start)
                        last_saved = have
                        while have < want:
                            buf = resp.read(min(1024 * 1024, want - have))
                            if not buf:
                                break
                            fh.write(buf)
                            have += len(buf)
                            if have - last_saved >= 16 * 1024 * 1024 or have >= want:
                                fh.flush()
                                save_progress(idx, have)
                                last_saved = have
                if have >= want:
                    return
                if have > before:
                    failures = 0
                    time.sleep(1)
                    continue
                failures += 1
                time.sleep(min(15, 2 * failures))
            except urllib.error.HTTPError as exc:
                if exc.code == 429:
                    raise
                failures += 1
                if failures >= max_failures:
                    raise
                time.sleep(min(15, 2 * failures))
            except Exception:
                if have > before:
                    save_progress(idx, have)
                    failures = 0
                    time.sleep(1)
                    continue
                failures += 1
                if failures >= max_failures:
                    raise
                time.sleep(min(15, 2 * failures))
        raise RuntimeError(f"Slice {idx} incomplete for {url}")

    with concurrent.futures.ThreadPoolExecutor(max_workers=connections) as ex:
        list(ex.map(fetch_slice, ranges))

    part.replace(dest)
    state_path.unlink(missing_ok=True)
    return dest.stat().st_size


def cmd_download(args: argparse.Namespace) -> int:
    dest = Path(args.dest)
    if dest.exists() and not args.force:
        sz = dest.stat().st_size
        if sz > 0:
            print(f"SKIP {dest.name} ({sz / 1048576:.2f} MiB)")
            return 0

    t0 = time.time()
    size, accepts_ranges = probe_url(args.url)
    use_multi = (
        args.connections > 1
        and accepts_ranges
        and size is not None
        and size >= 16 * 1024 * 1024
    )
    if use_multi:
        try:
            got = download_multi_range(args.url, dest, size, args.connections)
        except Exception as exc:
            print(f"WARN multi-range fallback to single for {dest.name}: {exc}", file=sys.stderr)
            got = download_single(args.url, dest, size)
    else:
        got = download_single(args.url, dest, size)
    dt = max(0.001, time.time() - t0)
    print(f"OK   {dest.name} ({got / 1048576:.2f} MiB in {dt:.1f}s, {(got / 1048576) / dt:.2f} MiB/s)")
    return 0


def cmd_decompress(args: argparse.Namespace) -> int:
    src = Path(args.src)
    dest = Path(args.dest)
    if dest.exists() and not args.force and dest.stat().st_size > 0:
        print(f"SKIP decompress {dest.name} ({dest.stat().st_size / 1048576:.2f} MiB)")
        return 0
    dest.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest.with_suffix(dest.suffix + ".tmp")
    t0 = time.time()
    kind = args.kind
    max_bytes = int(args.max_mb * 1048576) if args.max_mb and args.max_mb > 0 else 0
    written = 0

    if kind == "bz2":
        opener = lambda p: bz2.open(p, "rb")
    elif kind == "gz":
        opener = lambda p: gzip.open(p, "rb")
    elif kind == "zip-member":
        with zipfile.ZipFile(src, "r") as zf:
            members = [m for m in zf.infolist() if not m.is_dir()]
            if args.member:
                matches = [m for m in members if m.filename.lower().endswith(args.member.lower())]
                if not matches:
                    raise RuntimeError(f"Member {args.member} not found in {src}")
                target = matches[0]
            else:
                target = max(members, key=lambda m: m.file_size)
            with zf.open(target, "r") as inp, tmp.open("wb") as out:
                while True:
                    chunk = inp.read(4 * 1024 * 1024)
                    if not chunk:
                        break
                    out.write(chunk)
                    written += len(chunk)
        tmp.replace(dest)
        dt = max(0.001, time.time() - t0)
        print(f"OK   extracted {dest.name} ({written / 1048576:.2f} MiB in {dt:.1f}s)")
        return 0
    else:
        raise ValueError(f"Unsupported kind: {kind}")

    with opener(src) as inp, tmp.open("wb") as out:
        while True:
            want = 4 * 1024 * 1024
            if max_bytes > 0:
                rem = max_bytes - written
                if rem <= 0:
                    break
                want = min(want, rem)
            chunk = inp.read(want)
            if not chunk:
                break
            out.write(chunk)
            written += len(chunk)
    tmp.replace(dest)
    dt = max(0.001, time.time() - t0)
    print(f"OK   decompressed {dest.name} ({written / 1048576:.2f} MiB in {dt:.1f}s)")
    return 0


def cmd_extract_tar(args: argparse.Namespace) -> int:
    src = Path(args.src)
    dest_dir = Path(args.dest)
    if dest_dir.exists() and not args.force and any(dest_dir.iterdir()):
        print(f"SKIP extract-tar {dest_dir.name} (already populated)")
        return 0
    dest_dir.mkdir(parents=True, exist_ok=True)
    t0 = time.time()
    count = 0
    with tarfile.open(src, "r:*") as tf:
        for member in tf:
            # Skip symlinks/hardlinks/special devices on Windows to avoid privilege errors, keep real files/dirs
            if not (member.isfile() or member.isdir()):
                continue
            rel = Path(member.name)
            if rel.is_absolute() or ".." in rel.parts:
                continue
            out_path = dest_dir / rel
            if member.isdir():
                out_path.mkdir(parents=True, exist_ok=True)
            else:
                out_path.parent.mkdir(parents=True, exist_ok=True)
                try:
                    inp = tf.extractfile(member)
                    if inp is not None:
                        with inp, out_path.open("wb") as out:
                            shutil.copyfileobj(inp, out, length=1024 * 1024)
                        count += 1
                except OSError:
                    # Skip Windows reserved names (e.g. aux/con/nul) if present in Linux kernel trees
                    continue
    dt = max(0.001, time.time() - t0)
    print(f"OK   extracted {count} files from {src.name} -> {dest_dir} in {dt:.1f}s")
    return 0


def cmd_build_sqlite_tsv(args: argparse.Namespace) -> int:
    import sqlite3

    src = Path(args.src)
    dest = Path(args.dest)
    if dest.exists() and not args.force and dest.stat().st_size > 0:
        print(f"SKIP build-sqlite-tsv {dest.name} ({dest.stat().st_size / 1048576:.2f} MiB)")
        return 0
    dest.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest.with_suffix(dest.suffix + ".tmp")
    if tmp.exists():
        tmp.unlink()
    t0 = time.time()
    max_rows = int(args.max_rows) if args.max_rows and args.max_rows > 0 else 0
    con = sqlite3.connect(str(tmp))
    try:
        con.execute("PRAGMA journal_mode=OFF")
        con.execute("PRAGMA synchronous=OFF")
        con.execute("PRAGMA temp_store=MEMORY")
        con.execute(
            """CREATE TABLE geonames (
                geonameid INTEGER PRIMARY KEY,
                name TEXT,
                asciiname TEXT,
                latitude REAL,
                longitude REAL,
                feature_class TEXT,
                feature_code TEXT,
                country_code TEXT,
                population INTEGER,
                timezone TEXT,
                modification_date TEXT
            )"""
        )
        con.execute(
            """CREATE TABLE country_summary (
                country_code TEXT PRIMARY KEY,
                place_count INTEGER,
                total_population INTEGER
            )"""
        )
        batch: list[tuple] = []
        rows = 0
        with src.open("r", encoding="utf-8", errors="replace") as fh:
            for line in fh:
                parts = line.rstrip("\r\n").split("\t")
                if len(parts) < 19:
                    continue
                try:
                    gid = int(parts[0])
                    lat = float(parts[4]) if parts[4] else 0.0
                    lon = float(parts[5]) if parts[5] else 0.0
                    pop = int(parts[14]) if parts[14] else 0
                except ValueError:
                    continue
                batch.append((gid, parts[1], parts[2], lat, lon, parts[6], parts[7], parts[8], pop, parts[17], parts[18]))
                rows += 1
                if len(batch) >= 50000:
                    con.executemany("INSERT OR IGNORE INTO geonames VALUES (?,?,?,?,?,?,?,?,?,?,?)", batch)
                    batch.clear()
                if max_rows > 0 and rows >= max_rows:
                    break
        if batch:
            con.executemany("INSERT OR IGNORE INTO geonames VALUES (?,?,?,?,?,?,?,?,?,?,?)", batch)
        con.execute(
            "INSERT INTO country_summary SELECT country_code, COUNT(*), SUM(population) FROM geonames GROUP BY country_code"
        )
        con.execute("CREATE INDEX idx_geonames_country ON geonames(country_code)")
        con.commit()
    finally:
        con.close()
    tmp.replace(dest)
    dt = max(0.001, time.time() - t0)
    print(f"OK   built real SQLite {dest.name} ({rows} rows, {dest.stat().st_size / 1048576:.2f} MiB in {dt:.1f}s)")
    return 0


def cmd_pack_zip64(args: argparse.Namespace) -> int:
    dest = Path(args.dest)
    if dest.exists() and not args.force and dest.stat().st_size > 0:
        print(f"SKIP pack-zip64 {dest.name} ({dest.stat().st_size / 1048576:.2f} MiB)")
        return 0
    dest.parent.mkdir(parents=True, exist_ok=True)
    tmp = dest.with_suffix(dest.suffix + ".tmp")
    t0 = time.time()
    comp = zipfile.ZIP_DEFLATED if args.compress else zipfile.ZIP_STORED
    count = 0
    with zipfile.ZipFile(tmp, "w", compression=comp, allowZip64=True) as zf:
        for raw_src in args.inputs:
            src = Path(raw_src)
            if src.is_file():
                zf.write(src, arcname=src.name)
                count += 1
            elif src.is_dir():
                for root, _, files in os.walk(src):
                    root_p = Path(root)
                    for fn in files:
                        fp = root_p / fn
                        rel = fp.relative_to(src).as_posix()
                        try:
                            zf.write(fp, arcname=rel)
                            count += 1
                        except OSError:
                            continue
            else:
                raise FileNotFoundError(f"pack-zip64 input not found: {src}")
    tmp.replace(dest)
    dt = max(0.001, time.time() - t0)
    print(f"OK   packed ZIP64 {dest.name} ({count} entries, {dest.stat().st_size / 1048576:.2f} MiB in {dt:.1f}s)")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_dl = sub.add_parser("download")
    p_dl.add_argument("--url", required=True)
    p_dl.add_argument("--dest", required=True)
    p_dl.add_argument("--connections", type=int, default=1)
    p_dl.add_argument("--force", action="store_true")
    p_dl.set_defaults(func=cmd_download)

    p_dec = sub.add_parser("decompress")
    p_dec.add_argument("--src", required=True)
    p_dec.add_argument("--dest", required=True)
    p_dec.add_argument("--kind", choices=["bz2", "gz", "zip-member"], required=True)
    p_dec.add_argument("--member", default="")
    p_dec.add_argument("--max-mb", type=int, default=0)
    p_dec.add_argument("--force", action="store_true")
    p_dec.set_defaults(func=cmd_decompress)

    p_tar = sub.add_parser("extract-tar")
    p_tar.add_argument("--src", required=True)
    p_tar.add_argument("--dest", required=True)
    p_tar.add_argument("--force", action="store_true")
    p_tar.set_defaults(func=cmd_extract_tar)

    p_z64 = sub.add_parser("pack-zip64")
    p_z64.add_argument("--dest", required=True)
    p_z64.add_argument("--compress", action="store_true")
    p_z64.add_argument("--force", action="store_true")
    p_z64.add_argument("inputs", nargs="+")
    p_z64.set_defaults(func=cmd_pack_zip64)

    p_sq = sub.add_parser("build-sqlite-tsv")
    p_sq.add_argument("--src", required=True)
    p_sq.add_argument("--dest", required=True)
    p_sq.add_argument("--max-rows", type=int, default=3000000)
    p_sq.add_argument("--force", action="store_true")
    p_sq.set_defaults(func=cmd_build_sqlite_tsv)

    args = ap.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
