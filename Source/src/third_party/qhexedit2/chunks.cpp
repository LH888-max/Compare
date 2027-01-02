/*
* QHexEdit is a Hex Editor Widget for the Qt Framework
* Copyright (C) 2010-2025 Winfried Simon
*
* This library is free software; you can redistribute it and/or
* modify it under the terms of the GNU Lesser General Public
* License as published by the Free Software Foundation; either
* version 2.1 of the License, or (at your option) any later version.
*
* This library is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
* Lesser General Public License for more details.
*
* You should have received a copy of the GNU Lesser General Public
* License along with this library; if not, see
* https://www.gnu.org/licenses/
*/
// Modified 2026-08-07 for Compare: expose changed-byte count,
// preserve already-open output devices and interpret count as a byte count.
#include "chunks.h"
#include <algorithm>
#include <limits.h>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#endif

#define NORMAL 0
#define HIGHLIGHTED 1

#define BUFFER_SIZE 0x10000
#define CHUNK_SIZE 0x1000
#define READ_CHUNK_MASK Q_INT64_C(0xfffffffffffff000)
static constexpr qint64 kSlidingCacheBytes = 256 * 1024;

// ***************************************** Constructors and file settings

Chunks::Chunks(QObject *parent): QObject(parent), _ioDevice(nullptr), _pos(0), _size(0)
{
    QBuffer *buf = new QBuffer(this);
    setIODevice(*buf);
}

Chunks::Chunks(QIODevice &ioDevice, QObject *parent): QObject(parent), _ioDevice(nullptr), _pos(0), _size(0)
{
    setIODevice(ioDevice);
}

Chunks::~Chunks()
{
    releaseDevice();
}

void Chunks::releaseDevice() const
{
    if (_ioDevice && _ioDevice->isOpen())
        _ioDevice->close();
}

void Chunks::setReadSuspended(bool suspended)
{
    _readSuspended = suspended;
    if (suspended)
    {
        _readCache.clear();
        _readCachePos = -1;
        releaseDevice();
    }
}

namespace {

bool openDeviceReadOnlyShared(QIODevice *device, const QString &fallbackPath = QString())
{
    if (!device)
        return false;
#ifdef Q_OS_WIN
    if (QFile *file = qobject_cast<QFile *>(device))
    {
        if (file->fileName().isEmpty() && !fallbackPath.isEmpty())
            file->setFileName(fallbackPath);
        const QString path = !file->fileName().isEmpty() ? file->fileName() : fallbackPath;
        const QString nativePath = QDir::toNativeSeparators(path);
        if (!nativePath.isEmpty())
        {
            const std::wstring wpath = nativePath.toStdWString();
            const HANDLE handle = CreateFileW(
                wpath.c_str(),
                GENERIC_READ,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS,
                nullptr);
            if (handle != INVALID_HANDLE_VALUE)
            {
                const int fd = _open_osfhandle(reinterpret_cast<intptr_t>(handle), _O_RDONLY | _O_BINARY);
                if (fd != -1)
                {
                    if (file->open(fd, QIODevice::ReadOnly, QFileDevice::AutoCloseHandle))
                        return true;
                    _close(fd);
                }
                else
                {
                    CloseHandle(handle);
                }
            }
        }
    }
#endif
    return device->open(QIODevice::ReadOnly);
}

} // namespace

bool Chunks::ensureDeviceOpen() const
{
    if (!_ioDevice || _readSuspended)
        return false;
    if (_ioDevice->isOpen())
        return true;
    ++_openCount;
    return openDeviceReadOnlyShared(_ioDevice.data(), _sourceFileName);
}

QByteArray Chunks::readFromDeviceCached(qint64 devPos, qint64 count) const
{
    if (count <= 0 || devPos < 0 || !_ioDevice)
        return QByteArray();

    // Serve directly from 256 KiB sliding page cache on hit (0 syscalls).
    if (_readCachePos >= 0
        && devPos >= _readCachePos
        && (devPos + count) <= (_readCachePos + _readCache.size()))
    {
        return _readCache.mid(static_cast<qsizetype>(devPos - _readCachePos),
                              static_cast<qsizetype>(count));
    }

    if (!ensureDeviceOpen())
        return QByteArray();

    // Large sequential reads bypass the small cache to avoid wasting copies.
    if (count >= kSlidingCacheBytes)
    {
        if (!_ioDevice->seek(devPos))
            return QByteArray();
        return _ioDevice->read(count);
    }

    const qint64 pageStart = devPos & READ_CHUNK_MASK;
    const qint64 fetchLen = qMax(kSlidingCacheBytes, (devPos - pageStart) + count);
    if (!_ioDevice->seek(pageStart))
        return QByteArray();
    _readCache = _ioDevice->read(fetchLen);
    _readCachePos = pageStart;
    if (devPos < _readCachePos || devPos >= _readCachePos + _readCache.size())
        return QByteArray();
    const qint64 avail = (_readCachePos + _readCache.size()) - devPos;
    return _readCache.mid(static_cast<qsizetype>(devPos - _readCachePos),
                          static_cast<qsizetype>(qMin(count, avail)));
}

bool Chunks::setIODevice(QIODevice &ioDevice)
{
    if (_ioDevice && _ioDevice != &ioDevice && _ioDevice->isOpen())
        _ioDevice->close();
    _ioDevice = &ioDevice;
    _sourceFileName.clear();
    if (auto *f = qobject_cast<QFile *>(&ioDevice))
        _sourceFileName = f->fileName();
    _readCache.clear();
    _readCachePos = -1;
    _readSuspended = false;
    bool ok = _ioDevice->isOpen() ? true : (++_openCount, openDeviceReadOnlyShared(_ioDevice.data(), _sourceFileName));
    if (ok)   // Keep read-only handle open persistently for O(1) cached scrolling
    {
        _size = _ioDevice->size();
    }
    else                                        // Fallback is an empty buffer
    {
        QBuffer *buf = new QBuffer(this);
        buf->open(QIODevice::ReadOnly);
        _ioDevice = buf;
        _size = 0;
    }
    _chunks.clear();
    _pos = 0;
    return ok;
}


// ***************************************** Getting data out of Chunks

QByteArray Chunks::data(qint64 pos, qint64 maxSize, QByteArray *highlighted) const
{
    qint64 ioDelta = 0;
    int chunkIdx = 0;

    QByteArray buffer;

    // Do some checks and some arrangements
    if (highlighted)
        highlighted->clear();

    if (pos < 0 || pos >= _size)
        return buffer;

    if (maxSize < 0)
        maxSize = _size - pos;
    else if ((pos + maxSize) > _size)
        maxSize = _size - pos;

    if (maxSize <= 0)
        return buffer;

    // Fast path: unedited file (common viewing/comparing case) hits 256 KiB page cache directly.
    if (_chunks.isEmpty())
    {
        buffer = readFromDeviceCached(pos, maxSize);
        if (highlighted)
            *highlighted = QByteArray(buffer.size(), NORMAL);
        return buffer;
    }

    buffer.reserve(static_cast<qsizetype>(qMin<qint64>(maxSize, BUFFER_SIZE * 4)));
    while (maxSize > 0)
    {
        qint64 nextChunkAbsPos = LLONG_MAX;
        while (chunkIdx < _chunks.count())
        {
            const Chunk &chunk = _chunks.at(chunkIdx);
            if (chunk.absPos > pos)
            {
                nextChunkAbsPos = chunk.absPos;
                break;
            }
            chunkIdx += 1;
            const qint64 chunkOfs = pos - chunk.absPos;
            const qint64 chunkSize = static_cast<qint64>(chunk.data.size());
            if (chunkOfs >= chunkSize)
            {
                ioDelta += CHUNK_SIZE - chunkSize;
                continue;
            }
            qint64 count;
            if (maxSize > (chunkSize - chunkOfs))
            {
                count = chunkSize - chunkOfs;
                ioDelta += CHUNK_SIZE - chunkSize;
            }
            else
            {
                count = maxSize;
            }
            if (count > 0)
            {
                buffer.append(chunk.data.constData() + chunkOfs, static_cast<qsizetype>(count));
                maxSize -= count;
                pos += count;
                if (highlighted)
                    highlighted->append(chunk.dataChanged.constData() + chunkOfs, static_cast<qsizetype>(count));
            }
            if (maxSize <= 0)
                break;
        }

        if ((maxSize > 0) && (pos < nextChunkAbsPos))
        {
            const qint64 byteCount = ((nextChunkAbsPos - pos) > maxSize)
                ? maxSize
                : (nextChunkAbsPos - pos);
            maxSize -= byteCount;
            const QByteArray readBuffer = readFromDeviceCached(pos + ioDelta, byteCount);
            buffer.append(readBuffer);
            if (highlighted)
                highlighted->append(readBuffer.size(), NORMAL);
            pos += readBuffer.size();
            if (readBuffer.size() != byteCount)
                break;
        }
    }
    return buffer;
}

bool Chunks::write(QIODevice &iODevice, qint64 pos, qint64 count) const
{
    if (pos < 0 || pos > _size || count < -1)
        return false;
    if (count == -1)
        count = _size - pos;
    const qint64 end = qMin(_size, pos + count);
    const bool wasOpen = iODevice.isOpen();
    bool ok = wasOpen || iODevice.open(QIODevice::WriteOnly);
    if (ok)
    {
        for (qint64 idx=pos; idx < end; idx += BUFFER_SIZE)
        {
            const qint64 expected = qMin<qint64>(BUFFER_SIZE, end - idx);
            QByteArray ba = data(idx, expected);
            if (ba.size() != expected || iODevice.write(ba) != expected)
            {
                ok = false;
                break;
            }
        }
        if (!wasOpen)
            iODevice.close();
    }
    return ok;
}

bool Chunks::writeStreamSnapshot(
    const QString &sourcePath,
    qint64 logicalSize,
    const QList<Chunk> &dirtyChunks,
    QIODevice &output,
    const std::function<bool()> &shouldCancel,
    const std::function<void(qint64 written, qint64 total)> &onProgress)
{
    if (logicalSize < 0)
        return false;
    QFile srcFile(sourcePath);
    bool srcOpened = false;
    auto ensureSrcOpen = [&]() -> bool {
        if (srcOpened)
            return true;
        if (sourcePath.isEmpty())
            return false;
        srcOpened = openDeviceReadOnlyShared(&srcFile);
        return srcOpened;
    };
    const bool wasOpen = output.isOpen();
    bool ok = wasOpen || output.open(QIODevice::WriteOnly);
    qint64 pos = 0;
    qint64 ioDelta = 0;
    int chunkIdx = 0;
    QByteArray copyBuf;
    copyBuf.resize(BUFFER_SIZE);

    while (ok && pos < logicalSize)
    {
        if (shouldCancel && shouldCancel())
        {
            ok = false;
            break;
        }
        if (chunkIdx < dirtyChunks.size() && dirtyChunks.at(chunkIdx).absPos <= pos)
        {
            const Chunk &chunk = dirtyChunks.at(chunkIdx++);
            const qint64 chunkSize = static_cast<qint64>(chunk.data.size());
            const qint64 chunkOfs = pos - chunk.absPos;
            if (chunkOfs < chunkSize)
            {
                const qint64 toWrite = qMin(chunkSize - chunkOfs, logicalSize - pos);
                if (toWrite > 0)
                {
                    if (output.write(chunk.data.constData() + chunkOfs, toWrite) != toWrite)
                    {
                        ok = false;
                        break;
                    }
                    pos += toWrite;
                    if (onProgress)
                        onProgress(pos, logicalSize);
                }
            }
            ioDelta += CHUNK_SIZE - chunkSize;
            continue;
        }

        const qint64 nextBoundary = (chunkIdx < dirtyChunks.size())
            ? qMin(logicalSize, dirtyChunks.at(chunkIdx).absPos)
            : logicalSize;
        qint64 remaining = nextBoundary - pos;
        if (remaining > 0)
        {
            if (!ensureSrcOpen() || !srcFile.seek(pos + ioDelta))
            {
                ok = false;
                break;
            }
            while (remaining > 0)
            {
                if (shouldCancel && shouldCancel())
                {
                    ok = false;
                    break;
                }
                const qint64 step = qMin<qint64>(BUFFER_SIZE, remaining);
                const qint64 got = srcFile.read(copyBuf.data(), step);
                if (got != step || output.write(copyBuf.constData(), got) != got)
                {
                    ok = false;
                    break;
                }
                pos += got;
                remaining -= got;
                if (onProgress)
                    onProgress(pos, logicalSize);
            }
        }
    }

    if (srcOpened)
        srcFile.close();
    if (!wasOpen)
        output.close();
    return ok;
}

bool Chunks::writeInPlace(QIODevice &iODevice) const
{
    if (!iODevice.isOpen() || !iODevice.isWritable())
        return false;
    for (const Chunk &chunk : _chunks)
    {
        const int len = qMin(chunk.data.size(), chunk.dataChanged.size());
        int i = 0;
        while (i < len)
        {
            while (i < len && chunk.dataChanged.at(i) == 0)
                ++i;
            if (i >= len)
                break;
            const int runStart = i;
            while (i < len && chunk.dataChanged.at(i) != 0)
                ++i;
            const int runLen = i - runStart;
            const qint64 targetPos = chunk.absPos + runStart;
            if (targetPos < 0 || targetPos + runLen > _size)
                return false;
            if (!iODevice.seek(targetPos))
                return false;
            if (iODevice.write(chunk.data.constData() + runStart, runLen) != runLen)
                return false;
        }
    }
    return true;
}


// ***************************************** Set and get highlighting infos

void Chunks::setDataChanged(qint64 pos, bool dataChanged)
{
    if ((pos < 0) || (pos >= _size))
        return;
    int chunkIdx = getChunkIndex(pos);
    qint64 posInBa = pos - _chunks[chunkIdx].absPos;
    _chunks[chunkIdx].dataChanged[(int)posInBa] = char(dataChanged);
}

bool Chunks::dataChanged(qint64 pos) const
{
    if (_chunks.isEmpty() || pos < 0 || pos >= _size)
        return false;
    const auto it = std::upper_bound(
        _chunks.cbegin(), _chunks.cend(), pos,
        [](qint64 p, const Chunk &c) { return p < c.absPos; });
    if (it == _chunks.cbegin())
        return false;
    const Chunk &chunk = *(it - 1);
    const qint64 rel = pos - chunk.absPos;
    if (rel >= 0 && rel < chunk.dataChanged.size())
        return chunk.dataChanged.at(static_cast<qsizetype>(rel)) != 0;
    return false;
}

qint64 Chunks::changedByteCount() const
{
    qint64 count = 0;
    foreach (const Chunk &chunk, _chunks)
        for (int i = 0; i < chunk.dataChanged.size(); ++i)
            if (chunk.dataChanged.at(i) != 0)
                ++count;
    return count;
}


// ***************************************** Search API

qint64 Chunks::indexOf(const QByteArray &ba, qint64 from) const
{
    qint64 result = -1;
    QByteArray buffer;

    for (qint64 pos=from; (pos < _size) && (result < 0); pos += BUFFER_SIZE)
    {
        buffer = data(pos, BUFFER_SIZE + ba.size() - 1);
        int findPos = buffer.indexOf(ba);
        if (findPos >= 0)
            result = pos + (qint64)findPos;
    }
    return result;
}

qint64 Chunks::lastIndexOf(const QByteArray &ba, qint64 from) const
{
    qint64 result = -1;
    QByteArray buffer;

    for (qint64 pos=from; (pos > 0) && (result < 0); pos -= BUFFER_SIZE)
    {
        qint64 sPos = pos - BUFFER_SIZE - (qint64)ba.size() + 1;
        if (sPos < 0)
            sPos = 0;
        buffer = data(sPos, pos - sPos);
        int findPos = buffer.lastIndexOf(ba);
        if (findPos >= 0)
            result = sPos + (qint64)findPos;
    }
    return result;
}


// ***************************************** Char manipulations

bool Chunks::insert(qint64 pos, char b)
{
    if ((pos < 0) || (pos > _size))
        return false;
    if (_size == 0)
    {
        Chunk chunk;
        chunk.absPos = 0;
        chunk.data = QByteArray(1, b);
        chunk.dataChanged = QByteArray(1, char(1));
        _chunks.append(chunk);
        _size = 1;
        _pos = 0;
        return true;
    }
    int chunkIdx;
    if (pos == _size)
        chunkIdx = getChunkIndex(pos-1);
    else
        chunkIdx = getChunkIndex(pos);
    qint64 posInBa = pos - _chunks[chunkIdx].absPos;
    _chunks[chunkIdx].data.insert(posInBa, b);
    _chunks[chunkIdx].dataChanged.insert(posInBa, char(1));
    for (int idx=chunkIdx+1; idx < _chunks.size(); idx++)
        _chunks[idx].absPos += 1;
    _size += 1;
    _pos = pos;
    return true;
}

bool Chunks::overwrite(qint64 pos, char b)
{
    if ((pos < 0) || (pos >= _size))
        return false;
    int chunkIdx = getChunkIndex(pos);
    qint64 posInBa = pos - _chunks[chunkIdx].absPos;
    _chunks[chunkIdx].data[(int)posInBa] = b;
    _chunks[chunkIdx].dataChanged[(int)posInBa] = char(1);
    _pos = pos;
    return true;
}

bool Chunks::removeAt(qint64 pos)
{
    if ((pos < 0) || (pos >= _size))
        return false;
    int chunkIdx = getChunkIndex(pos);
    qint64 posInBa = pos - _chunks[chunkIdx].absPos;
    if (posInBa < 0 || posInBa >= _chunks[chunkIdx].data.size())
        return false;
    _chunks[chunkIdx].data.remove(posInBa, 1);
    _chunks[chunkIdx].dataChanged.remove(posInBa, 1);
    for (int idx=chunkIdx+1; idx < _chunks.size(); idx++)
        _chunks[idx].absPos -= 1;
    _size -= 1;
    _pos = pos;
    return true;
}

bool Chunks::overwriteRange(qint64 pos, const QByteArray &ba,
                            QByteArray *prevData, QByteArray *prevChanged)
{
    const qint64 len = ba.size();
    if (len == 0)
        return true;
    if (pos < 0 || pos + len > _size)
        return false;
    if (prevData || prevChanged)
    {
        QByteArray hl;
        const QByteArray old = data(pos, len, prevChanged ? &hl : nullptr);
        if (old.size() != len)
            return false;
        if (prevData) *prevData = old;
        if (prevChanged) *prevChanged = hl;
    }
    qint64 offset = 0;
    while (offset < len)
    {
        const qint64 curPos = pos + offset;
        const int chunkIdx = getChunkIndex(curPos);
        Chunk &chunk = _chunks[chunkIdx];
        const qint64 inChunk = curPos - chunk.absPos;
        const qint64 avail = chunk.data.size() - inChunk;
        if (avail <= 0)
            return false;
        const qint64 take = qMin(len - offset, avail);
        memcpy(chunk.data.data() + inChunk, ba.constData() + offset, static_cast<size_t>(take));
        memset(chunk.dataChanged.data() + inChunk, 1, static_cast<size_t>(take));
        offset += take;
    }
    _pos = pos + len - 1;
    return true;
}

bool Chunks::restoreRange(qint64 pos, const QByteArray &ba, const QByteArray &changedFlags)
{
    const qint64 len = ba.size();
    if (len == 0)
        return true;
    if (pos < 0 || pos + len > _size || changedFlags.size() != len)
        return false;
    qint64 offset = 0;
    while (offset < len)
    {
        const qint64 curPos = pos + offset;
        const int chunkIdx = getChunkIndex(curPos);
        Chunk &chunk = _chunks[chunkIdx];
        const qint64 inChunk = curPos - chunk.absPos;
        const qint64 avail = chunk.data.size() - inChunk;
        if (avail <= 0)
            return false;
        const qint64 take = qMin(len - offset, avail);
        memcpy(chunk.data.data() + inChunk, ba.constData() + offset, static_cast<size_t>(take));
        memcpy(chunk.dataChanged.data() + inChunk, changedFlags.constData() + offset, static_cast<size_t>(take));
        offset += take;
    }
    _pos = pos;
    return true;
}

bool Chunks::insertRange(qint64 pos, const QByteArray &ba, const QByteArray *changedFlags)
{
    const qint64 len = ba.size();
    if (len == 0)
        return true;
    if (pos < 0 || pos > _size)
        return false;
    const QByteArray flags = (changedFlags && changedFlags->size() == len)
        ? *changedFlags
        : QByteArray(static_cast<qsizetype>(len), char(1));
    if (_size == 0)
    {
        Chunk chunk;
        chunk.absPos = 0;
        chunk.data = ba;
        chunk.dataChanged = flags;
        _chunks.append(chunk);
        _size = len;
        _pos = 0;
        return true;
    }
    const int chunkIdx = (pos == _size) ? getChunkIndex(pos - 1) : getChunkIndex(pos);
    const qint64 posInBa = pos - _chunks[chunkIdx].absPos;
    _chunks[chunkIdx].data.insert(static_cast<qsizetype>(posInBa), ba);
    _chunks[chunkIdx].dataChanged.insert(static_cast<qsizetype>(posInBa), flags);
    for (int idx = chunkIdx + 1; idx < _chunks.size(); ++idx)
        _chunks[idx].absPos += len;
    _size += len;
    _pos = pos;
    return true;
}

bool Chunks::removeRange(qint64 pos, qint64 len,
                         QByteArray *removedData, QByteArray *removedChanged)
{
    if (len <= 0)
        return true;
    if (pos < 0 || pos >= _size)
        return false;
    const qint64 clampedLen = qMin(len, _size - pos);
    if (removedData || removedChanged)
    {
        QByteArray hl;
        const QByteArray old = data(pos, clampedLen, removedChanged ? &hl : nullptr);
        if (old.size() != clampedLen)
            return false;
        if (removedData) *removedData = old;
        if (removedChanged) *removedChanged = hl;
    }
    qint64 remaining = clampedLen;
    while (remaining > 0)
    {
        const int chunkIdx = getChunkIndex(pos);
        Chunk &chunk = _chunks[chunkIdx];
        const qint64 inChunk = pos - chunk.absPos;
        const qint64 avail = chunk.data.size() - inChunk;
        if (avail <= 0)
            return false;
        const qint64 take = qMin(remaining, avail);
        chunk.data.remove(static_cast<qsizetype>(inChunk), static_cast<qsizetype>(take));
        chunk.dataChanged.remove(static_cast<qsizetype>(inChunk), static_cast<qsizetype>(take));
        for (int idx = chunkIdx + 1; idx < _chunks.size(); ++idx)
            _chunks[idx].absPos -= take;
        _size -= take;
        remaining -= take;
    }
    _pos = pos;
    return true;
}


// ***************************************** Utility functions

char Chunks::operator[](qint64 pos) const
{
    const QByteArray bytes = data(pos, 1);
    return bytes.isEmpty() ? char(0) : bytes.at(0);
}

qint64 Chunks::pos() const
{
    return _pos;
}

qint64 Chunks::size() const
{
    return _size;
}

int Chunks::getChunkIndex(qint64 absPos) const
{
    // This routine checks, if there is already a copied chunk available. If os, it
    // returns a reference to it. If there is no copied chunk available, original
    // data will be copied into a new chunk.

    int foundIdx = -1;
    int insertIdx = 0;
    qint64 ioDelta = 0;


    for (int idx=0; idx < _chunks.size(); idx++)
    {
        const Chunk &chunk = _chunks.at(idx);
        if ((absPos >= chunk.absPos) && (absPos < (chunk.absPos + chunk.data.size())))
        {
            foundIdx = idx;
            break;
        }
        if (absPos < chunk.absPos)
        {
            insertIdx = idx;
            break;
        }
        ioDelta += chunk.data.size() - CHUNK_SIZE;
        insertIdx = idx + 1;
    }

    if (foundIdx == -1)
    {
        Chunk newChunk;
        qint64 readAbsPos = absPos - ioDelta;
        qint64 readPos = (readAbsPos & READ_CHUNK_MASK);
        newChunk.data = readFromDeviceCached(readPos, CHUNK_SIZE);
        newChunk.absPos = absPos - (readAbsPos - readPos);
        newChunk.dataChanged = QByteArray(newChunk.data.size(), char(0));
        _chunks.insert(insertIdx, newChunk);
        foundIdx = insertIdx;
    }
    return foundIdx;
}


#ifdef MODUL_TEST
int Chunks::chunkSize()
{
    return _chunks.size();
}

#endif
