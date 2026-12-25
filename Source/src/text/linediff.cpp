#include "linediff.h"

#include "xdiff.h"
#include "xxhash.h"

#include <QHash>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstring>
#include <vector>

namespace linediff {
namespace {

constexpr qint64 kMaxRawXdiffBytes = 256ll * 1024ll * 1024ll;

// Append a line to the xdiff input buffer preserving leading indentation
// and blank lines (for XDF_INDENT_HEURISTIC) while escaping '\n' and '\\'
// so embedded newlines or NUL bytes never split a record.
void appendEscapedLine(std::vector<char>* buf, const QByteArray& line)
{
    const char* data = line.constData();
    const int len = line.size();
    for (int i = 0; i < len; ++i) {
        const char ch = data[i];
        if (ch == '\n') {
            buf->push_back('\\');
            buf->push_back('n');
        } else if (ch == '\\') {
            buf->push_back('\\');
            buf->push_back('\\');
        } else {
            buf->push_back(ch);
        }
    }
    buf->push_back('\n');
}

// Estimate whether raw escaped serialization fits safely under xdiff's 32-bit long size limit.
bool fitsRawBudget(const QVector<QByteArray>& seqA,
                   int a0,
                   int a1,
                   const QVector<QByteArray>& seqB,
                   int b0,
                   int b1)
{
    qint64 totalA = 0;
    for (int i = a0; i < a1; ++i) {
        totalA += static_cast<qint64>(seqA.at(i).size()) * 2 + 1;
        if (totalA > kMaxRawXdiffBytes) return false;
    }
    qint64 totalB = 0;
    for (int j = b0; j < b1; ++j) {
        totalB += static_cast<qint64>(seqB.at(j).size()) * 2 + 1;
        if (totalB > kMaxRawXdiffBytes) return false;
    }
    return true;
}

// Collision-free compact line representation preserving leading indentation
// for gigantic inputs (>256 MiB per diff slice) so xdiff's long mmfile_t never overflows.
void buildHashedBuffers(const QVector<QByteArray>& seqA,
                        int a0,
                        int a1,
                        const QVector<QByteArray>& seqB,
                        int b0,
                        int b1,
                        std::vector<char>* bufA,
                        std::vector<char>* bufB)
{
    struct BucketEntry {
        const QByteArray* sample = nullptr;
        int id = 0;
    };
    QHash<quint64, QVector<BucketEntry>> table;
    table.reserve((a1 - a0) + (b1 - b0));
    int nextId = 1;

    auto resolveId = [&](const QByteArray& line) -> int {
        const quint64 h = XXH3_64bits(line.constData(), static_cast<size_t>(line.size()));
        auto& bucket = table[h];
        for (const BucketEntry& entry : std::as_const(bucket)) {
            if (*entry.sample == line) return entry.id;
        }
        const int id = nextId++;
        bucket.append(BucketEntry{ &line, id });
        return id;
    };

    auto appendCompact = [&](std::vector<char>* dst, const QByteArray& line) {
        if (line.isEmpty()) {
            dst->push_back('\n');
            return;
        }
        int ws = 0;
        const int maxWs = qMin(static_cast<int>(line.size()), 64);
        while (ws < maxWs && (line.at(ws) == ' ' || line.at(ws) == '\t')) {
            dst->push_back(line.at(ws));
            ++ws;
        }
        const int id = resolveId(line);
        char tag[32];
        const int n = std::snprintf(tag, sizeof(tag), "%d\n", id);
        if (n > 0) {
            dst->insert(dst->end(), tag, tag + n);
        }
    };

    bufA->reserve(static_cast<size_t>(a1 - a0) * 12);
    for (int i = a0; i < a1; ++i) {
        appendCompact(bufA, seqA.at(i));
    }
    bufB->reserve(static_cast<size_t>(b1 - b0) * 12);
    for (int j = b0; j < b1; ++j) {
        appendCompact(bufB, seqB.at(j));
    }
}

struct HunkCollector {
    int baseA = 0;
    int baseB = 0;
    int curA = 0;
    int curB = 0;
    const CancelCallback* shouldCancel = nullptr;
    bool* canceled = nullptr;
    QVector<MatchPair>* out = nullptr;
    int hunkCount = 0;
};

int onXdiffHunk(long startA, long countA, long startB, long countB, void* priv)
{
    auto* ctx = static_cast<HunkCollector*>(priv);
    if ((++ctx->hunkCount & 63) == 0 && ctx->shouldCancel && (*ctx->shouldCancel)()) {
        if (ctx->canceled) *ctx->canceled = true;
        return -1;
    }
    const int gapA = static_cast<int>(startA) - ctx->curA;
    const int gapB = static_cast<int>(startB) - ctx->curB;
    const int matched = qMin(gapA, gapB);
    for (int k = 0; k < matched; ++k) {
        ctx->out->append(MatchPair{ ctx->baseA + ctx->curA + k, ctx->baseB + ctx->curB + k });
    }
    ctx->curA = static_cast<int>(startA + countA);
    ctx->curB = static_cast<int>(startB + countB);
    return 0;
}

void runXdiffMatches(const QVector<QByteArray>& seqA,
                     int a0,
                     int a1,
                     const QVector<QByteArray>& seqB,
                     int b0,
                     int b1,
                     unsigned long xdiffFlags,
                     const CancelCallback& shouldCancel,
                     bool* canceled,
                     QVector<MatchPair>* out)
{
    if (!canceled || !out) return;
    *canceled = false;
    out->clear();
    if (a0 >= a1 || b0 >= b1) return;

    // Fast O(N) common prefix & suffix trimming using XXH3_64bits pre-check + exact compare.
    while (a0 < a1 && b0 < b1) {
        const QByteArray& la = seqA.at(a0);
        const QByteArray& lb = seqB.at(b0);
        if (la.size() != lb.size()
            || XXH3_64bits(la.constData(), static_cast<size_t>(la.size()))
                != XXH3_64bits(lb.constData(), static_cast<size_t>(lb.size()))
            || la != lb) {
            break;
        }
        out->append(MatchPair{ a0, b0 });
        ++a0;
        ++b0;
    }

    QVector<MatchPair> suffix;
    while (a0 < a1 && b0 < b1) {
        const QByteArray& la = seqA.at(a1 - 1);
        const QByteArray& lb = seqB.at(b1 - 1);
        if (la.size() != lb.size()
            || XXH3_64bits(la.constData(), static_cast<size_t>(la.size()))
                != XXH3_64bits(lb.constData(), static_cast<size_t>(lb.size()))
            || la != lb) {
            break;
        }
        suffix.append(MatchPair{ a1 - 1, b1 - 1 });
        --a1;
        --b1;
    }

    const auto flushSuffix = [&]() {
        out->reserve(out->size() + suffix.size());
        for (int i = suffix.size() - 1; i >= 0; --i) {
            out->append(suffix.at(i));
        }
    };

    if (a0 >= a1 || b0 >= b1) {
        flushSuffix();
        return;
    }
    if (shouldCancel && shouldCancel()) {
        *canceled = true;
        return;
    }

    std::vector<char> bufA;
    std::vector<char> bufB;
    if (fitsRawBudget(seqA, a0, a1, seqB, b0, b1)) {
        size_t estA = 0;
        for (int i = a0; i < a1; ++i) estA += static_cast<size_t>(seqA.at(i).size()) + 1;
        size_t estB = 0;
        for (int j = b0; j < b1; ++j) estB += static_cast<size_t>(seqB.at(j).size()) + 1;
        bufA.reserve(estA);
        bufB.reserve(estB);
        for (int i = a0; i < a1; ++i) appendEscapedLine(&bufA, seqA.at(i));
        for (int j = b0; j < b1; ++j) appendEscapedLine(&bufB, seqB.at(j));
    } else {
        buildHashedBuffers(seqA, a0, a1, seqB, b0, b1, &bufA, &bufB);
    }

    constexpr size_t kMaxLongBuf = static_cast<size_t>(LONG_MAX);
    if (bufA.size() > kMaxLongBuf || bufB.size() > kMaxLongBuf) {
        flushSuffix();
        return;
    }

    mmfile_t mf1{};
    mf1.ptr = bufA.empty() ? nullptr : bufA.data();
    mf1.size = static_cast<long>(bufA.size());

    mmfile_t mf2{};
    mf2.ptr = bufB.empty() ? nullptr : bufB.data();
    mf2.size = static_cast<long>(bufB.size());

    xpparam_t xpp{};
    xpp.flags = xdiffFlags;

    xdemitconf_t xecfg{};
    xecfg.ctxlen = 0;
    xecfg.interhunkctxlen = 0;
    xecfg.flags = 0;
    xecfg.hunk_func = &onXdiffHunk;

    HunkCollector collector;
    collector.baseA = a0;
    collector.baseB = b0;
    collector.shouldCancel = &shouldCancel;
    collector.canceled = canceled;
    collector.out = out;

    xdemitcb_t ecb{};
    ecb.priv = &collector;

    const int rc = xdl_diff(&mf1, &mf2, &xpp, &xecfg, &ecb);
    if (*canceled) {
        out->clear();
        return;
    }
    if (rc == 0) {
        const int remA = (a1 - a0) - collector.curA;
        const int remB = (b1 - b0) - collector.curB;
        const int tailMatched = qMin(remA, remB);
        for (int k = 0; k < tailMatched; ++k) {
            out->append(MatchPair{ a0 + collector.curA + k, b0 + collector.curB + k });
        }
    }
    flushSuffix();
}

} // namespace

quint64 hashLine64(const QByteArray& data)
{
    return static_cast<quint64>(XXH3_64bits(data.constData(), static_cast<size_t>(data.size())));
}

void histogramMatches(const QVector<QByteArray>& seqA,
                      int a0,
                      int a1,
                      const QVector<QByteArray>& seqB,
                      int b0,
                      int b1,
                      int /*maxSteps*/,
                      const CancelCallback& shouldCancel,
                      bool* canceled,
                      QVector<MatchPair>* out)
{
    runXdiffMatches(seqA, a0, a1, seqB, b0, b1,
                    XDF_HISTOGRAM_DIFF | XDF_INDENT_HEURISTIC,
                    shouldCancel, canceled, out);
}

void myersMatches(const QVector<QByteArray>& seqA,
                  int a0,
                  int a1,
                  const QVector<QByteArray>& seqB,
                  int b0,
                  int b1,
                  int /*maxSteps*/,
                  const CancelCallback& shouldCancel,
                  bool* canceled,
                  QVector<MatchPair>* out)
{
    runXdiffMatches(seqA, a0, a1, seqB, b0, b1,
                    XDF_INDENT_HEURISTIC,
                    shouldCancel, canceled, out);
}

void patienceMatches(const QVector<QByteArray>& seqA,
                     int a0,
                     int a1,
                     const QVector<QByteArray>& seqB,
                     int b0,
                     int b1,
                     int /*maxSteps*/,
                     const CancelCallback& shouldCancel,
                     bool* canceled,
                     QVector<MatchPair>* out)
{
    runXdiffMatches(seqA, a0, a1, seqB, b0, b1,
                    XDF_PATIENCE_DIFF | XDF_INDENT_HEURISTIC,
                    shouldCancel, canceled, out);
}

} // namespace linediff
