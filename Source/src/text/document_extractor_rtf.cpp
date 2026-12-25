#include "atomicdocumentwriter.h"
#include "document_extractor.h"
#include "textcodec.h"

#include <QByteArray>
#include <QFileInfo>
#include <QHash>
#include <QString>
#include <QVector>

#include <algorithm>
#include <cctype>

namespace textcompare {
namespace docext {
namespace {

constexpr qint64 kMaxRtfFileBytes = 32ll * 1024ll * 1024ll;
constexpr int kMaxExtractedChars = 32 * 1024 * 1024;
constexpr int kMaxRtfNestingDepth = 256;

QString text(const char* value) { return QString::fromUtf8(value); }

struct RtfGroupState {
    int uc = 1;
    int fontId = -1;
    int fontDeclId = -1;
    bool skip = false;
    bool inFontTbl = false;
    bool justOpened = true;
};

textcodec::Encoding encodingFromCodePage(int cpg)
{
    if (cpg == 65001) return textcodec::Encoding::Utf8;
    if (cpg == 936 || cpg == 54936) return textcodec::Encoding::Gb18030;
    return textcodec::Encoding::Windows1252;
}

bool isIgnorableDestination(const QByteArray& word)
{
    return word == "fonttbl" || word == "colortbl" || word == "stylesheet"
        || word == "pict" || word == "object" || word == "objdata"
        || word == "themedata" || word == "colorschememapping"
        || word == "datastore" || word == "latentstyles"
        || word == "listtable" || word == "listoverridetable"
        || word == "rsidtbl" || word == "mmathPr" || word == "generator"
        || word == "info" || word == "xmlnstbl" || word == "revtbl"
        || word == "pgdsctbl" || word == "fldinst" || word == "bkmkstart"
        || word == "bkmkend" || word == "xe" || word == "tc" || word == "rxe"
        || word == "filetbl" || word == "datafield" || word == "objclass"
        || word == "objname" || word == "panose" || word == "falt"
        || word == "blipuid" || word == "nonshppict";
}

int hexNibble(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

bool extractRtfText(const QString& path, QString* textOut, QString* error)
{
    if (!textOut) {
        if (error) *error = text("RTF 提取输出目标为空。");
        return false;
    }
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile()) {
        if (error) *error = text("无法打开 RTF 文档：") + path;
        return false;
    }
    if (fi.size() <= 0 || fi.size() > kMaxRtfFileBytes) {
        if (error) *error = text("RTF 文档为空或超过 32 MiB 读取上限：") + path;
        return false;
    }

    QByteArray raw;
    if (!atomicwriter::readBoundedFile(path, kMaxRtfFileBytes, &raw, error)) {
        if (error && error->isEmpty()) *error = text("无法读取 RTF 文档：") + path;
        return false;
    }

    const int n = raw.size();
    int i = 0;
    if (n >= 3 && static_cast<unsigned char>(raw.at(0)) == 0xEFu
        && static_cast<unsigned char>(raw.at(1)) == 0xBBu
        && static_cast<unsigned char>(raw.at(2)) == 0xBFu) {
        i = 3;
    }
    while (i < n && std::isspace(static_cast<unsigned char>(raw.at(i)))) ++i;
    if (i + 5 > n || raw.mid(i, 5) != "{\\rtf") {
        if (error) *error = text("不是有效的 RTF 文档头：") + path;
        return false;
    }

    QVector<RtfGroupState> stack;
    stack.reserve(32);
    textcodec::Encoding docEncoding = textcodec::Encoding::Windows1252;
    QHash<int, textcodec::Encoding> fontEncodings;

    QString out;
    out.reserve((std::min)(n / 2, 1024 * 1024));
    QByteArray pendingBytes;
    int unicodeSkipRemaining = 0;
    bool cellPendingSep = false;

    auto activeEncoding = [&]() -> textcodec::Encoding {
        if (!stack.isEmpty()) {
            const int fid = stack.last().fontId;
            if (fid >= 0 && fontEncodings.contains(fid)) {
                return fontEncodings.value(fid);
            }
        }
        return docEncoding;
    };

    auto appendVisible = [&](const QString& piece) {
        if (piece.isEmpty() || out.size() >= kMaxExtractedChars) return;
        if (cellPendingSep) {
            out.append(QStringLiteral(" | "));
            cellPendingSep = false;
        }
        out.append(piece);
    };

    auto appendVisibleChar = [&](QChar ch) {
        if (out.size() >= kMaxExtractedChars) return;
        if (cellPendingSep) {
            out.append(QStringLiteral(" | "));
            cellPendingSep = false;
        }
        out.append(ch);
    };

    auto flushPendingBytes = [&]() {
        if (pendingBytes.isEmpty()) return;
        const QString decoded = textcodec::decodeLine(pendingBytes, activeEncoding());
        pendingBytes.clear();
        appendVisible(decoded);
    };

    bool sawRootClose = false;
    while (i < n && out.size() < kMaxExtractedChars) {
        const unsigned char c = static_cast<unsigned char>(raw.at(i));

        if (c == '{') {
            flushPendingBytes();
            unicodeSkipRemaining = 0;
            if (stack.size() >= kMaxRtfNestingDepth) {
                if (error) *error = text("RTF 文档分组嵌套深度超过安全上限（可能为畸形文件）。");
                return false;
            }
            RtfGroupState next;
            if (!stack.isEmpty()) {
                next.uc = stack.last().uc;
                next.fontId = stack.last().fontId;
                next.fontDeclId = stack.last().fontDeclId;
                next.skip = stack.last().skip;
                next.inFontTbl = stack.last().inFontTbl;
            }
            next.justOpened = true;
            stack.append(next);
            ++i;
            continue;
        }

        if (c == '}') {
            flushPendingBytes();
            unicodeSkipRemaining = 0;
            if (stack.isEmpty()) {
                if (error) *error = text("RTF 文档分组括号不匹配（多余的右花括号）。");
                return false;
            }
            stack.removeLast();
            ++i;
            if (stack.isEmpty()) {
                sawRootClose = true;
                break;
            }
            continue;
        }

        if (stack.isEmpty()) {
            ++i;
            continue;
        }

        RtfGroupState& state = stack.last();

        if (c == '\r' || c == '\n') {
            ++i;
            continue;
        }

        if (c == '\\') {
            ++i;
            if (i >= n) break;
            const unsigned char nextCh = static_cast<unsigned char>(raw.at(i));

            // Hex-escaped byte: \'xx
            if (nextCh == '\'') {
                ++i;
                if (i + 1 < n) {
                    const int hi = hexNibble(static_cast<unsigned char>(raw.at(i)));
                    const int lo = hexNibble(static_cast<unsigned char>(raw.at(i + 1)));
                    i += 2;
                    if (hi >= 0 && lo >= 0) {
                        state.justOpened = false;
                        if (unicodeSkipRemaining > 0) {
                            --unicodeSkipRemaining;
                        } else if (!state.skip) {
                            pendingBytes.append(static_cast<char>((hi << 4) | lo));
                        }
                    }
                }
                continue;
            }

            // Ignorable destination marker: \*
            if (nextCh == '*') {
                ++i;
                if (state.justOpened) {
                    state.skip = true;
                }
                continue;
            }

            // Control symbols (non-ASCII-letter)
            if (!std::isalpha(nextCh)) {
                ++i;
                state.justOpened = false;
                flushPendingBytes();
                if (nextCh == '\r' || nextCh == '\n') {
                    if (nextCh == '\r' && i < n && raw.at(i) == '\n') ++i;
                    if (!state.skip) {
                        cellPendingSep = false;
                        out.append(QLatin1Char('\n'));
                    }
                } else if (nextCh == '\\' || nextCh == '{' || nextCh == '}') {
                    if (unicodeSkipRemaining > 0) {
                        --unicodeSkipRemaining;
                    } else if (!state.skip) {
                        appendVisibleChar(QChar(nextCh));
                    }
                } else if (nextCh == '~') {
                    if (!state.skip) appendVisibleChar(QLatin1Char(' '));
                } else if (nextCh == '_') {
                    if (!state.skip) appendVisibleChar(QLatin1Char('-'));
                }
                continue;
            }

            // Control word: [a-zA-Z]+ followed by optional signed integer parameter and optional space delimiter
            const int wordStart = i;
            while (i < n && std::isalpha(static_cast<unsigned char>(raw.at(i)))) ++i;
            const QByteArray word = raw.mid(wordStart, i - wordStart);

            bool hasParam = false;
            bool neg = false;
            qint64 param = 0;
            if (i < n && (raw.at(i) == '-' || std::isdigit(static_cast<unsigned char>(raw.at(i))))) {
                hasParam = true;
                if (raw.at(i) == '-') {
                    neg = true;
                    ++i;
                }
                while (i < n && std::isdigit(static_cast<unsigned char>(raw.at(i)))) {
                    if (param < 1000000000ll) {
                        param = param * 10 + (raw.at(i) - '0');
                    }
                    ++i;
                }
                if (neg) param = -param;
            }
            if (i < n && raw.at(i) == ' ') {
                ++i; // RTF spec: single space delimits control word
            }

            // Binary skip (\binN) must be honored even inside skipped groups to keep braces balanced
            if (word == "bin" && hasParam && param > 0) {
                const int skipBytes = static_cast<int>(qMin<qint64>(param, n - i));
                i += skipBytes;
                state.justOpened = false;
                continue;
            }

            // Destination group detection
            if (state.justOpened && isIgnorableDestination(word)) {
                state.skip = true;
                if (word == "fonttbl") state.inFontTbl = true;
                state.justOpened = false;
                continue;
            }
            state.justOpened = false;

            if (state.inFontTbl) {
                if (word == "f" && hasParam) {
                    state.fontDeclId = static_cast<int>(param);
                } else if (word == "fcharset" && hasParam && state.fontDeclId >= 0) {
                    if (param == 134) {
                        fontEncodings.insert(state.fontDeclId, textcodec::Encoding::Gb18030);
                    } else if (param == 0) {
                        fontEncodings.insert(state.fontDeclId, textcodec::Encoding::Windows1252);
                    }
                }
                continue;
            }

            if (word == "ansicpg" && hasParam) {
                flushPendingBytes();
                docEncoding = encodingFromCodePage(static_cast<int>(param));
                continue;
            }
            if (word == "uc" && hasParam) {
                state.uc = static_cast<int>(qBound(qint64(0), param, qint64(16)));
                continue;
            }
            if (word == "f" && hasParam) {
                flushPendingBytes();
                state.fontId = static_cast<int>(param);
                continue;
            }

            if (state.skip) continue;

            if (word == "u" && hasParam) {
                flushPendingBytes();
                qint64 code = param;
                if (code < 0) code += 65536;
                if (code > 0 && code <= 0xFFFF) {
                    appendVisibleChar(QChar(static_cast<ushort>(code)));
                }
                unicodeSkipRemaining = state.uc;
                continue;
            }

            // Structural & typographic control words flush pending bytes first
            if (word == "par" || word == "line") {
                flushPendingBytes();
                unicodeSkipRemaining = 0;
                cellPendingSep = false;
                out.append(QLatin1Char('\n'));
            } else if (word == "tab") {
                flushPendingBytes();
                unicodeSkipRemaining = 0;
                appendVisibleChar(QLatin1Char('\t'));
            } else if (word == "cell" || word == "nestcell") {
                flushPendingBytes();
                unicodeSkipRemaining = 0;
                if (cellPendingSep) {
                    out.append(QStringLiteral(" | "));
                }
                cellPendingSep = true;
            } else if (word == "row" || word == "nestrow") {
                flushPendingBytes();
                unicodeSkipRemaining = 0;
                cellPendingSep = false;
                if (!out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
            } else if (word == "emdash") {
                flushPendingBytes();
                appendVisibleChar(QChar(0x2014));
            } else if (word == "endash") {
                flushPendingBytes();
                appendVisibleChar(QChar(0x2013));
            } else if (word == "lquote") {
                flushPendingBytes();
                appendVisibleChar(QChar(0x2018));
            } else if (word == "rquote") {
                flushPendingBytes();
                appendVisibleChar(QChar(0x2019));
            } else if (word == "ldblquote") {
                flushPendingBytes();
                appendVisibleChar(QChar(0x201C));
            } else if (word == "rdblquote") {
                flushPendingBytes();
                appendVisibleChar(QChar(0x201D));
            } else if (word == "bullet") {
                flushPendingBytes();
                appendVisibleChar(QChar(0x2022));
            } else if (word == "page") {
                flushPendingBytes();
                unicodeSkipRemaining = 0;
                cellPendingSep = false;
                if (!out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
            }
            continue;
        }

        // Plain character
        ++i;
        state.justOpened = false;
        if (state.inFontTbl) {
            if (c == ';') state.fontDeclId = -1;
            continue;
        }
        if (state.skip) continue;
        if (unicodeSkipRemaining > 0) {
            --unicodeSkipRemaining;
            continue;
        }
        if (c >= 0x80u) {
            pendingBytes.append(static_cast<char>(c));
        } else if (c >= 0x20u || c == '\t') {
            flushPendingBytes();
            appendVisibleChar(QChar(c));
        }
    }

    flushPendingBytes();
    if (!sawRootClose && !stack.isEmpty() && out.trimmed().isEmpty()) {
        if (error) *error = text("RTF 文档结构不完整（缺少结束花括号）。");
        return false;
    }
    if (out.trimmed().isEmpty()) {
        if (error) *error = text("RTF 文档未能提取到可比较的文本内容。");
        return false;
    }
    *textOut = out;
    return true;
}

} // namespace docext
} // namespace textcompare
