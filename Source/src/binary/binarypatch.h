#ifndef BINARYPATCH_H
#define BINARYPATCH_H

#include <QByteArray>
#include <QString>
#include <QVector>
#include <QtGlobal>

#include <functional>

namespace binpatch {

struct PatchChunk {
    quint64 offset = 0;
    quint64 targetOffset = 0;
    QByteArray originalBytes;
    QByteArray patchedBytes;
};

enum class PatchOpKind {
    Replace,
    Insert,
    Delete,
    Copy
};

struct PatchOp {
    PatchOpKind kind = PatchOpKind::Replace;
    quint64 sourceOffset = 0;
    quint64 targetOffset = 0;
    quint64 length = 0;
    QByteArray originalBytes;
    QByteArray patchedBytes;
};

struct BinaryPatch {
    int formatVersion = 2;
    quint64 sourceSize = 0;
    quint64 targetSize = 0;
    QString sourceSha256;
    QString targetSha256;
    QVector<PatchChunk> chunks;
    QVector<PatchOp> ops;
};

struct BuildPatchResult {
    bool ok = false;
    bool canceled = false;
    QString error;
    BinaryPatch patch;
    quint64 changedBytes = 0;
};

struct ApplyPatchResult {
    bool ok = false;
    bool canceled = false;
    QString error;
    int appliedChunks = 0;
    int conflictChunks = 0;
    quint64 bytesWritten = 0;
};

using CancelCallback = std::function<bool()>;

BuildPatchResult buildBinaryPatch(const QString& leftPath,
                                  const QString& rightPath,
                                  quint64 maxPatchPayloadBytes = 16ull * 1024ull * 1024ull,
                                  CancelCallback shouldCancel = CancelCallback());

QByteArray serializeBinaryPatch(const BinaryPatch& patch);

bool parseBinaryPatch(const QByteArray& raw,
                      BinaryPatch* patchOut,
                      QString* error = nullptr);

bool saveBinaryPatch(const QString& patchPath,
                     const BinaryPatch& patch,
                     QString* error = nullptr);

bool loadBinaryPatch(const QString& patchPath,
                     BinaryPatch* patchOut,
                     QString* error = nullptr);

ApplyPatchResult applyBinaryPatchToFile(const QString& targetPath,
                                        const BinaryPatch& patch,
                                        bool reverse = false,
                                        bool dryRun = false,
                                        CancelCallback shouldCancel = CancelCallback());

} // namespace binpatch

#endif // BINARYPATCH_H
