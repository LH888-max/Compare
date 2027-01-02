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
// Modified 2026-08-07 for Compare: expose changed-byte count and
// preserve already-open output devices during bounded streaming save.
#ifndef CHUNKS_H
#define CHUNKS_H

/** \cond docNever */

/*! The Chunks class is the storage backend for QHexEdit.
 *
 * When QHexEdit loads data, Chunks access them using a QIODevice interface. When the app uses
 * a QByteArray interface, QBuffer is used to provide again a QIODevice like interface. No data
 * will be changed, therefore Chunks opens the QIODevice in QIODevice::ReadOnly mode. After every
 * access Chunks closes the QIODevice, that's why external applications can overwrite files while
 * QHexEdit shows them.
 *
 * When the the user starts to edit the data, Chunks creates a local copy of a chunk of data (4
 * kilobytes) and notes all changes there. Parallel to that chunk, there is a second chunk,
 * which keep track of which bytes are changed and which not.
 *
 */

#include <QtCore>
#include <functional>

struct Chunk
{
    QByteArray data;
    QByteArray dataChanged;
    qint64 absPos;
};

class Chunks: public QObject
{
Q_OBJECT
public:
    // Constructors and file settings
    explicit Chunks(QObject *parent);
    Chunks(QIODevice &ioDevice, QObject *parent);
    ~Chunks() override;
    bool setIODevice(QIODevice &ioDevice);
    void releaseDevice() const;
    void setReadSuspended(bool suspended);
    bool isReadSuspended() const { return _readSuspended; }
    quint64 deviceOpenCount() const { return _openCount; }
    void resetDeviceOpenCount() { _openCount = 0; }

    // Getting data out of Chunks
    QByteArray data(qint64 pos=0, qint64 count=-1, QByteArray *highlighted=0) const;
    bool write(QIODevice &iODevice, qint64 pos=0, qint64 count=-1) const;
    bool writeInPlace(QIODevice &iODevice) const;
    QList<Chunk> cloneDirtyChunks() const { return _chunks; }
    static bool writeStreamSnapshot(
        const QString &sourcePath,
        qint64 logicalSize,
        const QList<Chunk> &dirtyChunks,
        QIODevice &output,
        const std::function<bool()> &shouldCancel = {},
        const std::function<void(qint64 written, qint64 total)> &onProgress = {});

    // Set and get highlighting infos
    void setDataChanged(qint64 pos, bool dataChanged);
    bool dataChanged(qint64 pos) const;
    qint64 changedByteCount() const;

    // Search API
    qint64 indexOf(const QByteArray &ba, qint64 from) const;
    qint64 lastIndexOf(const QByteArray &ba, qint64 from) const;

    // Char & block manipulations
    bool insert(qint64 pos, char b);
    bool overwrite(qint64 pos, char b);
    bool removeAt(qint64 pos);
    bool overwriteRange(qint64 pos, const QByteArray &ba,
                        QByteArray *prevData = nullptr,
                        QByteArray *prevChanged = nullptr);
    bool restoreRange(qint64 pos, const QByteArray &ba, const QByteArray &changedFlags);
    bool insertRange(qint64 pos, const QByteArray &ba,
                     const QByteArray *changedFlags = nullptr);
    bool removeRange(qint64 pos, qint64 len,
                     QByteArray *removedData = nullptr,
                     QByteArray *removedChanged = nullptr);

    // Utility functions
    char operator[](qint64 pos) const;
    qint64 pos() const;
    qint64 size() const;


private:
    bool ensureDeviceOpen() const;
    QByteArray readFromDeviceCached(qint64 devPos, qint64 count) const;
    int getChunkIndex(qint64 absPos) const;

    QPointer<QIODevice> _ioDevice;
    qint64 _pos;
    qint64 _size;
    mutable QList<Chunk> _chunks;
    mutable qint64 _readCachePos = -1;
    mutable QByteArray _readCache;
    QString _sourceFileName;
    mutable quint64 _openCount = 0;
    bool _readSuspended = false;

#ifdef MODUL_TEST
public:
    int chunkSize();
#endif
};

/** \endcond docNever */

#endif // CHUNKS_H
