import argparse
import json
from collections import Counter
from pathlib import Path

from PIL import Image


def classify(rgb: tuple[int, int, int]) -> str:
    red, green, blue = rgb
    if red > 245 and green > 245 and blue > 245:
        return "white"
    if red > 245 and 200 <= green <= 240 and 200 <= blue <= 240:
        return "pink"
    if red > 230 and green > 230 and blue < 180:
        return "yellow"
    if red > 230 and green > 230 and blue > 230:
        return "lightgray"
    if 180 <= red <= 230 and 180 <= green <= 230 and 180 <= blue <= 230:
        return "gray"
    if blue > 180 and red < 180:
        return "blueish"
    if red > 180 and green < 140 and blue < 140:
        return "red"
    if red < 80 and green < 80 and blue < 80:
        return "dark"
    return "other"


def row_bands(image: Image.Image, minimum_height: int) -> list[dict[str, object]]:
    width, height = image.size
    rows: list[tuple[str, float, Counter[str]]] = []
    for y in range(height):
        counts = Counter(classify(image.getpixel((x, y))) for x in range(width))
        dominant, count = counts.most_common(1)[0]
        rows.append((dominant, count / width, counts))

    bands: list[dict[str, object]] = []
    start = 0
    dominant = rows[0][0]
    for y, (current, _ratio, _counts) in enumerate(rows[1:], 1):
        if current != dominant:
            append_band(bands, rows, start, y - 1, dominant, minimum_height)
            start = y
            dominant = current
    append_band(bands, rows, start, height - 1, dominant, minimum_height)
    return bands


def append_band(
    bands: list[dict[str, object]],
    rows: list[tuple[str, float, Counter[str]]],
    start: int,
    end: int,
    dominant: str,
    minimum_height: int,
) -> None:
    height = end - start + 1
    if height < minimum_height:
        return
    average = sum(rows[y][1] for y in range(start, end + 1)) / height
    bands.append(
        {
            "start_y": start,
            "end_y": end,
            "height": height,
            "dominant": dominant,
            "average_dominant_ratio": round(average, 4),
        }
    )


def horizontal_lines(image: Image.Image, threshold: float) -> list[int]:
    width, height = image.size
    rows: list[int] = []
    for y in range(height):
        counts = Counter(classify(image.getpixel((x, y))) for x in range(width))
        lineish = (
            counts["gray"]
            + counts["dark"]
            + counts["red"]
            + counts["blueish"]
        ) / width
        if lineish >= threshold:
            rows.append(y)
    return rows


def summarize(path: Path, minimum_height: int, line_threshold: float) -> dict[str, object]:
    image = Image.open(path).convert("RGB")
    return {
        "path": str(path),
        "size": {"width": image.width, "height": image.height},
        "row_bands": row_bands(image, minimum_height),
        "horizontal_line_rows": horizontal_lines(image, line_threshold),
    }


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("reference", type=Path)
    parser.add_argument("actual", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--minimum-band-height", type=int, default=2)
    parser.add_argument("--line-threshold", type=float, default=0.45)
    args = parser.parse_args()

    reference = summarize(args.reference, args.minimum_band_height, args.line_threshold)
    actual = summarize(args.actual, args.minimum_band_height, args.line_threshold)
    if reference["size"] != actual["size"]:
        raise SystemExit(
            f"image sizes differ: reference={reference['size']}, actual={actual['size']}"
        )

    report = {
        "reference": reference,
        "actual": actual,
        "note": (
            "Heuristic row-band evidence for the 920x680 Text Compare frame. "
            "It is used to find layout/proportion drift; visual parity still "
            "requires screenshot review and product tests."
        ),
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        json.dumps(report, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
