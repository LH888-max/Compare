#ifndef BFC_BINARYPATCH_INTERNAL_H
#define BFC_BINARYPATCH_INTERNAL_H

#include "binarypatch.h"

#include <QString>

namespace binpatch_detail {

constexpr qint64 kStreamBufferBytes = 1024 * 1024;
constexpr quint64 kMaxSerializedPatchBytes = 32ull * 1024ull * 1024ull;
constexpr quint64 kSha256PrecheckLimit = 256ull * 1024ull * 1024ull;
constexpr int kMaxPatchChunks = 65536;
constexpr int kMaxPatchOps = 131072;

QString computeFileSha256(const QString& path,
                          const binpatch::CancelCallback& shouldCancel,
                          bool* canceled,
                          QString* error);

} // namespace binpatch_detail

#endif // BFC_BINARYPATCH_INTERNAL_H
