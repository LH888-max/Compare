#include "document_extractor_pdf_layout.h"

#include <QtMath>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace textcompare {
namespace docext {
namespace {

constexpr int kMaxGraphicsStackDepth = 64;
constexpr int kMaxLiteralStringDepth = 1024;
constexpr int kMaxLiteralStringBytes = 1024 * 1024;
constexpr int kMaxNumStackSize = 16;
constexpr int kMaxTjArrayItems = 65536;
constexpr double kMaxCoordAbs = 1e7;

struct PdfMatrix {
    double a = 1.0;
    double b = 0.0;
    double c = 0.0;
    double d = 1.0;
    double e = 0.0;
    double f = 0.0;
};

struct PdfGraphicsState {
    PdfMatrix ctm;
    QByteArray fontName;
    double fontSize = 12.0;
    double leading = 0.0;
    double charSpace = 0.0;
    double wordSpace = 0.0;
    double horizScale = 1.0;
    double rise = 0.0;
};

struct TjItem {
    bool isNumber = false;
    double adjust = 0.0;
    QByteArray rawBytes;
};

bool isFiniteClamped(double v)
{
    return std::isfinite(v) && std::fabs(v) <= kMaxCoordAbs;
}

double clampCoord(double v)
{
    if (!std::isfinite(v)) return 0.0;
    return (std::clamp)(v, -kMaxCoordAbs, kMaxCoordAbs);
}

PdfMatrix translationMatrix(double tx, double ty)
{
    return PdfMatrix{1.0, 0.0, 0.0, 1.0, clampCoord(tx), clampCoord(ty)};
}

PdfMatrix multiplyMatrix(const PdfMatrix& m1, const PdfMatrix& m2)
{
    return PdfMatrix{
        clampCoord(m1.a * m2.a + m1.b * m2.c),
        clampCoord(m1.a * m2.b + m1.b * m2.d),
        clampCoord(m1.c * m2.a + m1.d * m2.c),
        clampCoord(m1.c * m2.b + m1.d * m2.d),
        clampCoord(m1.e * m2.a + m1.f * m2.c + m2.e),
        clampCoord(m1.e * m2.b + m1.f * m2.d + m2.f)
    };
}

bool isPdfDelimiter(unsigned char c)
{
    return std::isspace(c) || c == '(' || c == ')' || c == '<' || c == '>'
        || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%';
}

void skipPdfInlineImage(const QByteArray& content, int* pos)
{
    const int n = content.size();
    int p = *pos;
    const int headerLimit = (std::min)(n, p + 4096);
    bool isAscii85 = false;
    int dataStart = -1;

    while (p < headerLimit) {
        const unsigned char c = static_cast<unsigned char>(content.at(p));
        if (std::isspace(c)) {
            ++p;
            continue;
        }
        if (c == '%') {
            while (p < headerLimit && content.at(p) != '\n' && content.at(p) != '\r') ++p;
            continue;
        }
        if (c == '/') {
            const int start = ++p;
            while (p < headerLimit && !isPdfDelimiter(static_cast<unsigned char>(content.at(p)))) ++p;
            const QByteArray name = content.mid(start, p - start);
            if (name == "A85" || name == "ASCII85Decode") isAscii85 = true;
            continue;
        }
        if (isPdfDelimiter(c)) {
            ++p;
            continue;
        }
        const int start = p;
        while (p < headerLimit && !isPdfDelimiter(static_cast<unsigned char>(content.at(p)))) ++p;
        const QByteArray kw = content.mid(start, p - start);
        if (kw == "BT") return; // Malformed BI without ID; do not consume text block
        if (kw == "ID") {
            if (p < n && content.at(p) == '\r') {
                ++p;
                if (p < n && content.at(p) == '\n') ++p;
            } else if (p < n && std::isspace(static_cast<unsigned char>(content.at(p)))) {
                ++p;
            }
            dataStart = p;
            break;
        }
    }
    if (dataStart < 0) return;

    auto isEiAt = [&](int idx) -> bool {
        if (idx < dataStart || idx + 1 >= n) return false;
        if (content.at(idx) != 'E' || content.at(idx + 1) != 'I') return false;
        const bool prevOk = (idx == dataStart)
            || std::isspace(static_cast<unsigned char>(content.at(idx - 1)))
            || (idx >= 2 && content.at(idx - 2) == '~' && content.at(idx - 1) == '>');
        if (!prevOk) return false;
        if (idx + 2 < n && !isPdfDelimiter(static_cast<unsigned char>(content.at(idx + 2)))) {
            return false;
        }
        int after = idx + 2;
        while (after < n && std::isspace(static_cast<unsigned char>(content.at(after)))) ++after;
        if (after >= n) return true;
        const unsigned char next = static_cast<unsigned char>(content.at(after));
        return next >= 0x21u && next <= 0x7Eu;
    };

    int scan = dataStart;
    if (isAscii85) {
        const int eod = content.indexOf("~>", dataStart);
        if (eod >= dataStart) scan = eod + 2;
    }
    while (scan + 1 < n) {
        const int ei = content.indexOf("EI", scan);
        if (ei < 0) {
            *pos = n;
            return;
        }
        if (isEiAt(ei)) {
            *pos = ei + 2;
            return;
        }
        scan = ei + 2;
    }
    *pos = n;
}

double estimateTextSpaceAdvance(const QString& piece, const PdfGraphicsState& state)
{
    if (piece.isEmpty()) return 0.0;
    const double fs = (state.fontSize > 1e-3) ? state.fontSize : 12.0;
    double total = 0.0;
    for (QChar ch : piece) {
        double w = 0.52 * fs;
        if (ch == QLatin1Char(' ')) {
            w = 0.28 * fs + state.wordSpace;
        } else if (isWideCjkChar(ch)) {
            w = 0.95 * fs;
        } else {
            const ushort u = ch.unicode();
            if (u == 'i' || u == 'l' || u == 'I' || u == 'j' || u == 'f'
                || u == 't' || u == 'r' || u == '.' || u == ',' || u == ';'
                || u == ':' || u == '!' || u == '|' || u == '\'' || u == '('
                || u == ')' || u == '[' || u == ']') {
                w = 0.32 * fs;
            } else if (u == 'W' || u == 'M' || u == 'm' || u == 'w'
                       || u == '@' || u == '%') {
                w = 0.78 * fs;
            } else if (u >= 'A' && u <= 'Z') {
                w = 0.64 * fs;
            }
        }
        total += (w + state.charSpace) * state.horizScale;
    }
    return total;
}

} // namespace

void collectPdfPageFragments(const QByteArray& content,
                             const PdfFontSelectCallback& onSelectFont,
                             const PdfDecodeStringCallback& onDecodeString,
                             int maxFragments,
                             QVector<PdfTextFragment>* outFragments)
{
    if (!outFragments || content.isEmpty() || maxFragments <= 0) return;

    const int n = content.size();
    int i = 0;
    bool inText = false;
    bool inArray = false;

    PdfGraphicsState state;
    QVector<PdfGraphicsState> gStack;
    gStack.reserve(16);

    PdfMatrix tm;
    PdfMatrix tlm;

    QByteArray lastName;
    QByteArray pendingStr;
    bool hasPendingStr = false;
    QVector<TjItem> tjItems;
    QVector<double> numStack;
    int streamSeq = outFragments->size();

    auto effectivePageMetrics = [&](double* pageX, double* pageY,
                                    double* pageFontSize, double* scaleX) {
        const PdfMatrix trm = multiplyMatrix(tm, state.ctm);
        const double sy = std::hypot(trm.c, trm.d);
        const double sx = std::hypot(trm.a, trm.b);
        const double fs = (state.fontSize > 1e-3) ? state.fontSize : 12.0;
        *scaleX = (sx > 1e-4) ? sx : 1.0;
        *pageFontSize = (std::clamp)(fs * ((sy > 1e-4) ? sy : 1.0), 1.0, 500.0);
        *pageX = clampCoord(trm.e);
        *pageY = clampCoord(trm.f + state.rise * ((sy > 1e-4) ? sy : 1.0));
    };

    auto appendFragment = [&](const QString& textPiece, double x, double y,
                              double fontSize, double widthEst) {
        if (textPiece.isEmpty() || outFragments->size() >= maxFragments) return;
        PdfTextFragment frag;
        frag.x = clampCoord(x);
        frag.y = clampCoord(y);
        frag.fontSize = (std::clamp)(fontSize, 1.0, 500.0);
        frag.widthEstimate = (std::clamp)(widthEst, 0.0, kMaxCoordAbs);
        frag.streamOrder = streamSeq++;
        frag.text = textPiece;
        outFragments->append(std::move(frag));
    };

    auto applyTextNewLine = [&]() {
        const double dy = (std::fabs(state.leading) > 1e-6)
            ? -state.leading
            : -((std::max)(6.0, state.fontSize) * 1.2);
        tlm = multiplyMatrix(translationMatrix(0.0, dy), tlm);
        tm = tlm;
    };

    auto showRawString = [&](const QByteArray& rawBytes) {
        if (!onDecodeString) return;
        const QString decoded = onDecodeString(rawBytes);
        double px = 0.0, py = 0.0, pfs = 12.0, sx = 1.0;
        effectivePageMetrics(&px, &py, &pfs, &sx);
        const double textAdv = estimateTextSpaceAdvance(decoded, state);
        const double pageAdv = textAdv * sx;
        if (!decoded.isEmpty()) {
            appendFragment(decoded, px, py, pfs, pageAdv);
        }
        tm = multiplyMatrix(translationMatrix(textAdv, 0.0), tm);
    };

    auto showTjArray = [&]() {
        if (!onDecodeString || tjItems.isEmpty()) return;
        QString runText;
        double runX = 0.0;
        double runY = 0.0;
        double runFs = 12.0;
        double runWidth = 0.0;

        auto flushRun = [&]() {
            if (!runText.isEmpty()) {
                appendFragment(runText, runX, runY, runFs, runWidth);
                runText.clear();
                runWidth = 0.0;
            }
        };

        for (const TjItem& item : std::as_const(tjItems)) {
            if (outFragments->size() >= maxFragments) break;
            if (!item.isNumber) {
                const QString decoded = onDecodeString(item.rawBytes);
                double px = 0.0, py = 0.0, pfs = 12.0, sx = 1.0;
                effectivePageMetrics(&px, &py, &pfs, &sx);
                const double textAdv = estimateTextSpaceAdvance(decoded, state);
                const double pageAdv = textAdv * sx;
                if (!decoded.isEmpty()) {
                    if (runText.isEmpty()) {
                        runText = decoded;
                        runX = px;
                        runY = py;
                        runFs = pfs;
                        runWidth = pageAdv;
                    } else {
                        runText.append(decoded);
                        runWidth = (std::max)(runWidth, (px + pageAdv) - runX);
                    }
                }
                tm = multiplyMatrix(translationMatrix(textAdv, 0.0), tm);
            } else {
                const double fs = (state.fontSize > 1e-3) ? state.fontSize : 12.0;
                const double txDelta = -(item.adjust / 1000.0) * fs * state.horizScale;
                double px = 0.0, py = 0.0, pfs = 12.0, sx = 1.0;
                effectivePageMetrics(&px, &py, &pfs, &sx);
                const double pageDelta = txDelta * sx;
                tm = multiplyMatrix(translationMatrix(txDelta, 0.0), tm);
                if (pageDelta >= pfs * 0.18 || pageDelta <= -pfs * 0.5) {
                    flushRun();
                } else if (!runText.isEmpty()) {
                    runWidth = (std::max)(0.0, runWidth + pageDelta);
                }
            }
        }
        flushRun();
        tjItems.clear();
    };

    while (i < n && outFragments->size() < maxFragments) {
        const unsigned char ch = static_cast<unsigned char>(content.at(i));
        if (std::isspace(ch)) {
            ++i;
            continue;
        }
        if (ch == '%') {
            while (i < n && content.at(i) != '\n' && content.at(i) != '\r') ++i;
            continue;
        }
        if (ch == '(') {
            ++i;
            QByteArray raw;
            int depth = 1;
            while (i < n && depth > 0) {
                const char c = content.at(i++);
                if (c == '\\' && i < n) {
                    const char esc = content.at(i++);
                    switch (esc) {
                    case 'n': if (raw.size() < kMaxLiteralStringBytes) raw.append('\n'); break;
                    case 'r': if (raw.size() < kMaxLiteralStringBytes) raw.append('\r'); break;
                    case 't': if (raw.size() < kMaxLiteralStringBytes) raw.append('\t'); break;
                    case 'b': if (raw.size() < kMaxLiteralStringBytes) raw.append('\b'); break;
                    case 'f': if (raw.size() < kMaxLiteralStringBytes) raw.append('\f'); break;
                    case '\r': if (i < n && content.at(i) == '\n') ++i; break;
                    case '\n': break;
                    case '(': case ')': case '\\':
                        if (raw.size() < kMaxLiteralStringBytes) raw.append(esc);
                        break;
                    default:
                        if (esc >= '0' && esc <= '7') {
                            int val = esc - '0';
                            for (int d = 0; d < 2 && i < n && content.at(i) >= '0' && content.at(i) <= '7'; ++d) {
                                val = val * 8 + (content.at(i++) - '0');
                            }
                            if (raw.size() < kMaxLiteralStringBytes) {
                                raw.append(static_cast<char>(val & 0xFF));
                            }
                        } else if (raw.size() < kMaxLiteralStringBytes) {
                            raw.append(esc);
                        }
                        break;
                    }
                } else if (c == '(') {
                    if (depth < kMaxLiteralStringDepth) ++depth;
                    if (raw.size() < kMaxLiteralStringBytes) raw.append(c);
                } else if (c == ')') {
                    --depth;
                    if (depth > 0 && raw.size() < kMaxLiteralStringBytes) raw.append(c);
                } else if (raw.size() < kMaxLiteralStringBytes) {
                    raw.append(c);
                }
            }
            if (inText) {
                if (inArray) {
                    if (tjItems.size() < kMaxTjArrayItems) {
                        tjItems.append(TjItem{false, 0.0, raw});
                    }
                } else {
                    pendingStr = raw;
                    hasPendingStr = true;
                }
            }
            continue;
        }
        if (ch == '<' && i + 1 < n && content.at(i + 1) == '<') {
            i += 2;
            continue;
        }
        if (ch == '>' && i + 1 < n && content.at(i + 1) == '>') {
            i += 2;
            continue;
        }
        if (ch == '<') {
            ++i;
            QByteArray hex;
            while (i < n && content.at(i) != '>') {
                if (std::isxdigit(static_cast<unsigned char>(content.at(i)))
                    && hex.size() < kMaxLiteralStringBytes * 2) {
                    hex.append(content.at(i));
                }
                ++i;
            }
            if (i < n) ++i;
            if (hex.size() % 2 == 1) hex.append('0');
            if (inText) {
                const QByteArray raw = QByteArray::fromHex(hex);
                if (inArray) {
                    if (tjItems.size() < kMaxTjArrayItems) {
                        tjItems.append(TjItem{false, 0.0, raw});
                    }
                } else {
                    pendingStr = raw;
                    hasPendingStr = true;
                }
            }
            continue;
        }
        if (ch == '/') {
            const int start = ++i;
            while (i < n && !isPdfDelimiter(static_cast<unsigned char>(content.at(i)))) ++i;
            lastName = content.mid(start, i - start);
            continue;
        }
        if (ch == '[') {
            inArray = true;
            tjItems.clear();
            ++i;
            continue;
        }
        if (ch == ']') {
            inArray = false;
            ++i;
            continue;
        }
        if (ch == '\'' || ch == '"') {
            ++i;
            if (inText) {
                if (ch == '"' && numStack.size() >= 2) {
                    state.wordSpace = numStack.at(numStack.size() - 2);
                    state.charSpace = numStack.at(numStack.size() - 1);
                }
                applyTextNewLine();
                if (hasPendingStr) {
                    showRawString(pendingStr);
                    hasPendingStr = false;
                    pendingStr.clear();
                }
            }
            numStack.clear();
            continue;
        }

        const int tokStart = i;
        while (i < n && !isPdfDelimiter(static_cast<unsigned char>(content.at(i)))) ++i;
        if (i == tokStart) {
            ++i;
            continue;
        }
        const QByteArray tok = content.mid(tokStart, i - tokStart);
        bool isNum = false;
        const double numVal = tok.toDouble(&isNum);
        if (isNum) {
            if (isFiniteClamped(numVal)) {
                if (inText && inArray) {
                    if (tjItems.size() < kMaxTjArrayItems) {
                        tjItems.append(TjItem{true, numVal, QByteArray()});
                    }
                } else if (!inArray) {
                    if (numStack.size() >= kMaxNumStackSize) numStack.removeFirst();
                    numStack.append(numVal);
                }
            }
            continue;
        }

        if (tok == "BI" && !inText) {
            skipPdfInlineImage(content, &i);
        } else if (tok == "q") {
            if (gStack.size() < kMaxGraphicsStackDepth) gStack.append(state);
        } else if (tok == "Q") {
            if (!gStack.isEmpty()) {
                state = gStack.takeLast();
                if (onSelectFont && !state.fontName.isEmpty()) {
                    onSelectFont(state.fontName);
                }
            }
        } else if (tok == "cm") {
            if (numStack.size() >= 6) {
                const int base = numStack.size() - 6;
                const PdfMatrix m{
                    numStack.at(base), numStack.at(base + 1),
                    numStack.at(base + 2), numStack.at(base + 3),
                    numStack.at(base + 4), numStack.at(base + 5)
                };
                state.ctm = multiplyMatrix(m, state.ctm);
            }
        } else if (tok == "BT") {
            inText = true;
            inArray = false;
            tm = PdfMatrix{};
            tlm = PdfMatrix{};
            hasPendingStr = false;
            pendingStr.clear();
            tjItems.clear();
        } else if (tok == "ET") {
            inText = false;
            inArray = false;
            hasPendingStr = false;
            pendingStr.clear();
            tjItems.clear();
        } else if (tok == "Tf") {
            state.fontName = lastName;
            if (!numStack.isEmpty()) {
                const double sz = std::fabs(numStack.last());
                state.fontSize = (sz > 1e-4 && sz <= 1000.0) ? sz : 12.0;
            }
            if (onSelectFont) onSelectFont(state.fontName);
            hasPendingStr = false;
            pendingStr.clear();
        } else if (tok == "TL") {
            if (!numStack.isEmpty()) state.leading = numStack.last();
        } else if (tok == "Tc") {
            if (!numStack.isEmpty()) state.charSpace = numStack.last();
        } else if (tok == "Tw") {
            if (!numStack.isEmpty()) state.wordSpace = numStack.last();
        } else if (tok == "Tz") {
            if (!numStack.isEmpty()) {
                state.horizScale = (std::clamp)(numStack.last(), 10.0, 1000.0) / 100.0;
            }
        } else if (tok == "Ts") {
            if (!numStack.isEmpty()) state.rise = numStack.last();
        } else if (inText) {
            if (tok == "Tm") {
                if (numStack.size() >= 6) {
                    const int base = numStack.size() - 6;
                    tm = PdfMatrix{
                        numStack.at(base), numStack.at(base + 1),
                        numStack.at(base + 2), numStack.at(base + 3),
                        numStack.at(base + 4), numStack.at(base + 5)
                    };
                    tlm = tm;
                }
                hasPendingStr = false;
                pendingStr.clear();
            } else if (tok == "Td" || tok == "TD") {
                if (numStack.size() >= 2) {
                    const double tx = numStack.at(numStack.size() - 2);
                    const double ty = numStack.at(numStack.size() - 1);
                    if (tok == "TD") state.leading = -ty;
                    tlm = multiplyMatrix(translationMatrix(tx, ty), tlm);
                    tm = tlm;
                }
                hasPendingStr = false;
                pendingStr.clear();
            } else if (tok == "T*") {
                applyTextNewLine();
                hasPendingStr = false;
                pendingStr.clear();
            } else if (tok == "Tj") {
                if (hasPendingStr) {
                    showRawString(pendingStr);
                    hasPendingStr = false;
                    pendingStr.clear();
                }
            } else if (tok == "TJ") {
                showTjArray();
            } else if (tok == "BDC" || tok == "BMC" || tok == "EMC") {
                hasPendingStr = false;
                pendingStr.clear();
                tjItems.clear();
            }
        }
        numStack.clear();
    }
}

} // namespace docext
} // namespace textcompare
