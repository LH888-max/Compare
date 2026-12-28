#include "structuredsemantic.h"
#include "structured_patch_internal.h"

#include <QHash>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <memory>
#include <vector>

namespace semantic {

namespace patch_detail {

bool applyTextEdits(const QString& original, QVector<TextEdit> edits, QString* out)
{
    if (edits.isEmpty()) {
        *out = original;
        return true;
    }
    std::sort(edits.begin(), edits.end(), [](const TextEdit& a, const TextEdit& b) {
        if (a.start != b.start) return a.start > b.start;
        return a.end > b.end;
    });
    for (int i = 1; i < edits.size(); ++i) {
        if (edits.at(i).end > edits.at(i - 1).start) return false;
    }
    QString result = original;
    for (const TextEdit& e : edits) {
        if (e.start < 0 || e.end < e.start || e.end > result.size()) return false;
        result.replace(e.start, e.end - e.start, e.replacement);
    }
    *out = std::move(result);
    return true;
}

QString detectEol(const QString& text)
{
    return text.contains(QStringLiteral("\r\n")) ? QStringLiteral("\r\n") : QStringLiteral("\n");
}

QString lineIndentAt(const QString& text, qsizetype pos)
{
    qsizetype ls = pos;
    while (ls > 0 && text.at(ls - 1) != QLatin1Char('\n')) --ls;
    qsizetype i = ls;
    while (i < text.size() && (text.at(i) == QLatin1Char(' ') || text.at(i) == QLatin1Char('\t'))) {
        ++i;
    }
    return text.mid(ls, i - ls);
}

} // namespace patch_detail

namespace {

using patch_detail::PatchEdit;
using patch_detail::TextEdit;
using patch_detail::applyTextEdits;
using patch_detail::detectEol;
using patch_detail::lineIndentAt;
using patch_detail::patchJsonc;

inline QString zh(const char* s)
{
    return QString::fromUtf8(s);
}

void collectMinimalEdits(const DiffNode& node,
                         const Document& targetDoc,
                         QVector<PatchEdit>* out)
{
    if (node.status == DiffStatus::Equal) return;
    const bool isRoot = (node.steps.size() == 1 && node.steps.first().kind == PathStep::Root);
    if (!isRoot && (node.status == DiffStatus::LeftOnly
                    || node.status == DiffStatus::RightOnly
                    || node.children.isEmpty())) {
        PatchEdit e;
        e.steps = node.steps;
        e.status = node.status;
        if (node.status != DiffStatus::LeftOnly) {
            e.newNode = findNodeBySteps(targetDoc, node.steps, &e.isXmlAttr, &e.newAttrVal);
        } else {
            e.isXmlAttr = (!node.steps.isEmpty() && node.steps.last().kind == PathStep::XmlAttr);
        }
        out->append(std::move(e));
        return;
    }
    for (const DiffNode& ch : node.children) {
        collectMinimalEdits(ch, targetDoc, out);
    }
}

// ---------- INI Line Patcher ----------

int findInlineCommentPos(const QString& valuePart, QLatin1Char c1, QLatin1Char c2)
{
    bool inSingle = false;
    bool inDouble = false;
    for (int i = 0; i < valuePart.size(); ++i) {
        const QChar c = valuePart.at(i);
        if (inSingle) {
            if (c == QLatin1Char('\'')) inSingle = false;
            continue;
        }
        if (inDouble) {
            if (c == QLatin1Char('\\')) { ++i; continue; }
            if (c == QLatin1Char('"')) inDouble = false;
            continue;
        }
        if (c == QLatin1Char('\'')) inSingle = true;
        else if (c == QLatin1Char('"')) inDouble = true;
        else if ((c == c1 || c == c2)
                 && i > 0 && (valuePart.at(i - 1) == QLatin1Char(' ')
                              || valuePart.at(i - 1) == QLatin1Char('\t'))) {
            return i;
        }
    }
    return -1;
}

QString formatIniScalar(const Node& node)
{
    switch (node.kind) {
    case Node::Bool: return node.boolVal ? QStringLiteral("true") : QStringLiteral("false");
    case Node::Number: return node.textVal;
    case Node::Null: return QString();
    default: return node.textVal;
    }
}

bool patchIni(const QString& originalText,
              const QVector<PatchEdit>& edits,
              QString* out)
{
    const QString eol = detectEol(originalText);
    const bool hadTrailNl = originalText.endsWith(QLatin1Char('\n'));
    QStringList lines = originalText.split(QLatin1Char('\n'));
    if (hadTrailNl && !lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    for (QString& l : lines) {
        if (l.endsWith(QLatin1Char('\r'))) l.chop(1);
    }

    struct SecInfo {
        QString nameLower;
        int headerLine = -1;
        int endLine = -1; // exclusive
        QHash<QString, int> keyLines;
    };
    QVector<SecInfo> sections;
    auto findSec = [&](const QString& nameLower) -> int {
        for (int i = 0; i < sections.size(); ++i) {
            if (sections.at(i).nameLower == nameLower) return i;
        }
        return -1;
    };
    int curSec = -1;
    QHash<QString, int> globalKeyLines;
    for (int i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char(';')) || trimmed.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (trimmed.startsWith(QLatin1Char('['))) {
            const int cb = trimmed.indexOf(QLatin1Char(']'));
            if (cb > 0) {
                const QString trailing = trimmed.mid(cb + 1).trimmed();
                if (trailing.isEmpty() || trailing.startsWith(QLatin1Char(';'))
                    || trailing.startsWith(QLatin1Char('#'))) {
                    if (curSec >= 0) sections[curSec].endLine = i;
                    const QString name = trimmed.mid(1, cb - 1).trimmed().toLower();
                    SecInfo info;
                    info.nameLower = name;
                    info.headerLine = i;
                    info.endLine = lines.size();
                    sections.append(std::move(info));
                    curSec = sections.size() - 1;
                    continue;
                }
            }
        }
        const int eq = trimmed.indexOf(QLatin1Char('='));
        const QString k = (eq > 0 ? trimmed.left(eq) : trimmed).trimmed().toLower();
        if (curSec >= 0) sections[curSec].keyLines.insert(k, i);
        else globalKeyLines.insert(k, i);
    }
    if (curSec >= 0) sections[curSec].endLine = lines.size();

    QSet<int> deletedLines;
    QHash<int, QStringList> appendAfterSection; // key = section headerLine (-1 = top globals)
    QVector<QPair<QString, const Node*>> newSections;

    for (const PatchEdit& e : edits) {
        if (e.steps.size() == 2 && e.steps.at(1).kind == PathStep::Key) {
            const QString keyName = e.steps.at(1).name;
            const QString keyLow = keyName.toLower();
            if (e.status == DiffStatus::Modified && e.newNode && e.newNode->kind != Node::Object) {
                const int ln = globalKeyLines.value(keyLow, -1);
                if (ln < 0) return false;
                const QString& origLine = lines.at(ln);
                const int eq = origLine.indexOf(QLatin1Char('='));
                if (eq < 0) return false;
                const QString rhs = origLine.mid(eq + 1);
                const int cm = findInlineCommentPos(rhs, QLatin1Char(';'), QLatin1Char('#'));
                const QString commentTail = cm >= 0 ? rhs.mid(cm - 1) : QString();
                const QString sep = (eq + 1 < origLine.size() && origLine.at(eq + 1) == QLatin1Char(' '))
                    ? QStringLiteral(" ") : QString();
                lines[ln] = origLine.left(eq + 1) + sep + formatIniScalar(*e.newNode) + commentTail;
            } else if (e.status == DiffStatus::LeftOnly) {
                if (globalKeyLines.contains(keyLow)) {
                    deletedLines.insert(globalKeyLines.value(keyLow));
                } else {
                    const int sIdx = findSec(keyLow);
                    if (sIdx < 0) return false;
                    for (int ln = sections.at(sIdx).headerLine; ln < sections.at(sIdx).endLine; ++ln) {
                        deletedLines.insert(ln);
                    }
                }
            } else if (e.status == DiffStatus::RightOnly && e.newNode) {
                if (e.newNode->kind == Node::Object) {
                    newSections.append({keyName, e.newNode});
                } else {
                    appendAfterSection[-1].append(keyName + QStringLiteral(" = ") + formatIniScalar(*e.newNode));
                }
            } else {
                return false;
            }
        } else if (e.steps.size() == 3
                   && e.steps.at(1).kind == PathStep::Key
                   && e.steps.at(2).kind == PathStep::Key) {
            const QString secName = e.steps.at(1).name;
            const QString keyName = e.steps.at(2).name;
            const int sIdx = findSec(secName.toLower());
            if (sIdx < 0) return false;
            const int ln = sections.at(sIdx).keyLines.value(keyName.toLower(), -1);
            if (e.status == DiffStatus::Modified && e.newNode && e.newNode->kind != Node::Object) {
                if (ln < 0) return false;
                const QString& origLine = lines.at(ln);
                const int eq = origLine.indexOf(QLatin1Char('='));
                if (eq < 0) return false;
                const QString rhs = origLine.mid(eq + 1);
                const int cm = findInlineCommentPos(rhs, QLatin1Char(';'), QLatin1Char('#'));
                const QString commentTail = cm >= 0 ? rhs.mid(cm - 1) : QString();
                const QString sep = (eq + 1 < origLine.size() && origLine.at(eq + 1) == QLatin1Char(' '))
                    ? QStringLiteral(" ") : QString();
                lines[ln] = origLine.left(eq + 1) + sep + formatIniScalar(*e.newNode) + commentTail;
            } else if (e.status == DiffStatus::LeftOnly) {
                if (ln < 0) return false;
                deletedLines.insert(ln);
            } else if (e.status == DiffStatus::RightOnly && e.newNode && e.newNode->kind != Node::Object) {
                appendAfterSection[sections.at(sIdx).headerLine].append(
                    keyName + QStringLiteral(" = ") + formatIniScalar(*e.newNode));
            } else {
                return false;
            }
        } else {
            return false;
        }
    }

    QStringList outLines;
    const auto globalAdds = appendAfterSection.value(-1);
    const int firstSecLine = sections.isEmpty() ? lines.size() : sections.first().headerLine;
    for (int i = 0; i < lines.size(); ++i) {
        if (i == firstSecLine && !globalAdds.isEmpty()) {
            outLines.append(globalAdds);
        }
        if (!deletedLines.contains(i)) outLines.append(lines.at(i));
        for (const auto& s : sections) {
            if (i == s.endLine - 1 && appendAfterSection.contains(s.headerLine)) {
                outLines.append(appendAfterSection.value(s.headerLine));
            }
        }
    }
    if (sections.isEmpty() && !globalAdds.isEmpty()) outLines.append(globalAdds);
    for (const auto& ns : newSections) {
        if (!outLines.isEmpty() && !outLines.last().isEmpty()) outLines.append(QString());
        outLines.append(QLatin1Char('[') + ns.first + QLatin1Char(']'));
        for (const auto& kv : ns.second->entries) {
            outLines.append(kv.first + QStringLiteral(" = ") + formatIniScalar(kv.second));
        }
    }
    *out = outLines.join(eol);
    if (hadTrailNl) out->append(eol);
    return true;
}

// ---------- YAML Line Patcher (preserves comments, order, indentation) ----------

int yamlLeadingSpaces(const QString& line)
{
    int i = 0;
    while (i < line.size() && line.at(i) == QLatin1Char(' ')) ++i;
    return i;
}

QString yamlCommentTail(const QString& rhs)
{
    const int cm = findInlineCommentPos(rhs, QLatin1Char('#'), QLatin1Char('#'));
    if (cm < 0) return QString();
    int wsStart = cm;
    while (wsStart > 0 && (rhs.at(wsStart - 1) == QLatin1Char(' ') || rhs.at(wsStart - 1) == QLatin1Char('\t'))) {
        --wsStart;
    }
    return rhs.mid(wsStart);
}

QString formatYamlScalarSimple(const Node& node)
{
    if (node.kind == Node::Bool) return node.boolVal ? QStringLiteral("true") : QStringLiteral("false");
    if (node.kind == Node::Null) return QStringLiteral("null");
    if (node.kind == Node::Number) return node.textVal;
    if (node.kind == Node::String && !node.textVal.contains(QLatin1Char('\n'))) {
        Document tmp;
        tmp.format = textcompare::StructuredFormat::Yaml;
        Node root;
        root.kind = Node::Object;
        root.entries.append({QStringLiteral("k"), node});
        tmp.root = std::move(root);
        QString s;
        if (serializeYamlDocument(tmp, &s)) {
            if (s.endsWith(QLatin1Char('\n'))) s.chop(1);
            if (s.startsWith(QStringLiteral("k: "))) return s.mid(3);
        }
    }
    return QString();
}

bool patchYaml(const QString& originalText,
               const QVector<PatchEdit>& edits,
               QString* out)
{
    const QString eol = detectEol(originalText);
    const bool hadTrailNl = originalText.endsWith(QLatin1Char('\n'));
    QStringList lines = originalText.split(QLatin1Char('\n'));
    if (hadTrailNl && !lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    for (QString& l : lines) {
        if (l.endsWith(QLatin1Char('\r'))) l.chop(1);
    }

    auto findKeyBlock = [&](int startLine, int endLine, int expectedIndent, const QString& key,
                            int* keyLineOut, int* blockEndOut, int* colonOut) -> bool {
        int blockIndent = -1;
        for (int i = startLine; i < endLine; ++i) {
            const QString& line = lines.at(i);
            const int ind = yamlLeadingSpaces(line);
            const QString trimmed = line.mid(ind);
            if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))
                || trimmed == QLatin1String("---") || trimmed == QLatin1String("...")) {
                continue;
            }
            if (blockIndent < 0) {
                if (expectedIndent >= 0 && ind < expectedIndent) return false;
                blockIndent = ind;
            }
            if (ind < blockIndent) break;
            if (ind != blockIndent) continue;
            if (trimmed.startsWith(QLatin1String("- "))) continue;
            const int cm = findInlineCommentPos(trimmed, QLatin1Char('#'), QLatin1Char('#'));
            const QString clean = cm >= 0 ? trimmed.left(cm).trimmed() : trimmed.trimmed();
            // Match key followed by `:` (ignoring colons inside quotes)
            QString candidateKey;
            int colon = -1;
            bool inSq = false;
            bool inDq = false;
            for (int p = 0; p < clean.size(); ++p) {
                const QChar ch = clean.at(p);
                if (inSq) {
                    if (ch == QLatin1Char('\'')) {
                        if (p + 1 < clean.size() && clean.at(p + 1) == QLatin1Char('\'')) ++p;
                        else inSq = false;
                    }
                    continue;
                }
                if (inDq) {
                    if (ch == QLatin1Char('\\')) { ++p; continue; }
                    if (ch == QLatin1Char('"')) inDq = false;
                    continue;
                }
                if (ch == QLatin1Char('\'')) { inSq = true; continue; }
                if (ch == QLatin1Char('"')) { inDq = true; continue; }
                if (ch == QLatin1Char(':')
                    && (p + 1 >= clean.size() || clean.at(p + 1) == QLatin1Char(' ')
                        || clean.at(p + 1) == QLatin1Char('\t'))) {
                    colon = ind + p;
                    candidateKey = clean.left(p).trimmed();
                    break;
                }
            }
            if (colon < 0) continue;
            if (candidateKey.size() >= 2
                && ((candidateKey.startsWith(QLatin1Char('"')) && candidateKey.endsWith(QLatin1Char('"')))
                    || (candidateKey.startsWith(QLatin1Char('\'')) && candidateKey.endsWith(QLatin1Char('\''))))) {
                candidateKey = candidateKey.mid(1, candidateKey.size() - 2);
            }
            if (candidateKey == key) {
                int bend = i + 1;
                while (bend < endLine) {
                    const int bi = yamlLeadingSpaces(lines.at(bend));
                    const QString bt = lines.at(bend).mid(bi);
                    if (bt.isEmpty() || bt.startsWith(QLatin1Char('#'))) { ++bend; continue; }
                    if (bi <= blockIndent) break;
                    ++bend;
                }
                while (bend > i + 1) {
                    const QString prevTrim = lines.at(bend - 1).trimmed();
                    if (prevTrim.isEmpty() || prevTrim.startsWith(QLatin1Char('#'))) --bend;
                    else break;
                }
                *keyLineOut = i;
                *blockEndOut = bend;
                *colonOut = colon;
                return true;
            }
        }
        return false;
    };

    QSet<int> deletedLines;
    struct PendingInsert { int afterLine = -1; QStringList newLines; };
    QVector<PendingInsert> inserts;

    for (const PatchEdit& e : edits) {
        if (e.steps.size() < 2) return false;
        int rangeStart = 0;
        int rangeEnd = lines.size();
        int minIndent = 0;
        int parentKeyLine = -1;
        bool parentOk = true;
        for (int s = 1; s + 1 < e.steps.size(); ++s) {
            if (e.steps.at(s).kind != PathStep::Key) { parentOk = false; break; }
            int kl = -1, be = -1, col = -1;
            if (!findKeyBlock(rangeStart, rangeEnd, minIndent, e.steps.at(s).name, &kl, &be, &col)) {
                parentOk = false;
                break;
            }
            parentKeyLine = kl;
            minIndent = yamlLeadingSpaces(lines.at(kl)) + 1;
            rangeStart = kl + 1;
            rangeEnd = be;
        }
        if (!parentOk || e.steps.last().kind != PathStep::Key) return false;
        const QString leafKey = e.steps.last().name;

        int kl = -1, be = -1, col = -1;
        const bool found = findKeyBlock(rangeStart, rangeEnd, minIndent, leafKey, &kl, &be, &col);
        if (e.status == DiffStatus::Modified) {
            if (!found || !e.newNode) return false;
            const QString rhs = lines.at(kl).mid(col + 1);
            const QString scalar = formatYamlScalarSimple(*e.newNode);
            if (!scalar.isEmpty() && be == kl + 1 && !rhs.trimmed().startsWith(QLatin1Char('|'))
                && !rhs.trimmed().startsWith(QLatin1Char('>'))) {
                lines[kl] = lines.at(kl).left(col + 1) + QLatin1Char(' ') + scalar + yamlCommentTail(rhs);
            } else {
                return false;
            }
        } else if (e.status == DiffStatus::LeftOnly) {
            if (!found) return false;
            for (int ln = kl; ln < be; ++ln) deletedLines.insert(ln);
        } else if (e.status == DiffStatus::RightOnly && e.newNode) {
            const QString scalar = formatYamlScalarSimple(*e.newNode);
            if (scalar.isEmpty()) return false;
            const int targetIndent = parentKeyLine >= 0 ? (yamlLeadingSpaces(lines.at(parentKeyLine)) + 2) : 0;
            const QString pad(targetIndent, QLatin1Char(' '));
            inserts.append(PendingInsert{rangeEnd - 1, {pad + leafKey + QStringLiteral(": ") + scalar}});
        } else {
            return false;
        }
    }

    QHash<int, QStringList> insertMap;
    for (const auto& ins : inserts) insertMap[ins.afterLine].append(ins.newLines);
    QStringList outLines;
    if (insertMap.contains(-1)) outLines.append(insertMap.value(-1));
    for (int i = 0; i < lines.size(); ++i) {
        if (!deletedLines.contains(i)) outLines.append(lines.at(i));
        if (insertMap.contains(i)) outLines.append(insertMap.value(i));
    }
    *out = outLines.join(eol);
    if (hadTrailNl) out->append(eol);
    return true;
}

// ---------- TOML Line Patcher ----------

bool patchToml(const QString& originalText,
               const QVector<PatchEdit>& edits,
               QString* out)
{
    const QString eol = detectEol(originalText);
    const bool hadTrailNl = originalText.endsWith(QLatin1Char('\n'));
    QStringList lines = originalText.split(QLatin1Char('\n'));
    if (hadTrailNl && !lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
    for (QString& l : lines) {
        if (l.endsWith(QLatin1Char('\r'))) l.chop(1);
    }

    struct SecInfo {
        QString path;
        int startLine = 0;
        int endLine = 0;
        QHash<QString, int> keyLines;
    };
    QVector<SecInfo> secs;
    SecInfo rootSec{QString(), 0, static_cast<int>(lines.size()), {}};
    secs.append(rootSec);
    int curSec = 0;
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (t.isEmpty() || t.startsWith(QLatin1Char('#'))) continue;
        if (t.startsWith(QLatin1Char('['))) {
            if (t.startsWith(QLatin1String("[["))) {
                // Array of tables: keep fallback-safe for edits inside [[...]]
                secs[curSec].endLine = i;
                SecInfo s{QStringLiteral("[[arr]]"), i, static_cast<int>(lines.size()), {}};
                secs.append(s);
                curSec = secs.size() - 1;
                continue;
            }
            const int cb = t.indexOf(QLatin1Char(']'));
            if (cb > 0) {
                secs[curSec].endLine = i;
                SecInfo s{t.mid(1, cb - 1).trimmed(), i, static_cast<int>(lines.size()), {}};
                secs.append(s);
                curSec = secs.size() - 1;
                continue;
            }
        }
        const int eq = t.indexOf(QLatin1Char('='));
        if (eq > 0) {
            secs[curSec].keyLines.insert(t.left(eq).trimmed(), i);
        }
    }
    secs[curSec].endLine = lines.size();

    auto formatTomlScalar = [](const Node& node) -> QString {
        switch (node.kind) {
        case Node::Bool: return node.boolVal ? QStringLiteral("true") : QStringLiteral("false");
        case Node::Number: return node.textVal;
        case Node::String: return jsonEscape(node.textVal);
        default: return QString();
        }
    };
    auto findSecIdx = [&](const QString& path) -> int {
        for (int i = 0; i < secs.size(); ++i) {
            if (secs.at(i).path == path) return i;
        }
        return -1;
    };

    QSet<int> deletedLines;
    QHash<int, QStringList> appendAfter;
    for (const PatchEdit& e : edits) {
        if (e.steps.size() < 2) return false;
        QStringList pathParts;
        for (int i = 1; i + 1 < e.steps.size(); ++i) {
            if (e.steps.at(i).kind != PathStep::Key) return false;
            pathParts.append(e.steps.at(i).name);
        }
        if (e.steps.last().kind != PathStep::Key) return false;
        const QString keyName = e.steps.last().name;
        const QString secPath = pathParts.join(QLatin1Char('.'));
        const int sIdx = findSecIdx(secPath);
        if (sIdx < 0) return false;
        const int ln = secs.at(sIdx).keyLines.value(keyName, -1);

        if (e.status == DiffStatus::Modified && e.newNode) {
            if (ln < 0) return false;
            const QString val = formatTomlScalar(*e.newNode);
            if (val.isEmpty()) return false;
            const QString& origLine = lines.at(ln);
            const int eq = origLine.indexOf(QLatin1Char('='));
            if (eq < 0) return false;
            const QString rhs = origLine.mid(eq + 1);
            const int cm = findInlineCommentPos(rhs, QLatin1Char('#'), QLatin1Char('#'));
            const QString tail = cm >= 0 ? rhs.mid(cm - 1) : QString();
            const QString sep = (eq + 1 < origLine.size() && origLine.at(eq + 1) == QLatin1Char(' '))
                ? QStringLiteral(" ") : QString();
            lines[ln] = origLine.left(eq + 1) + sep + val + tail;
        } else if (e.status == DiffStatus::LeftOnly) {
            if (ln < 0) return false;
            deletedLines.insert(ln);
        } else if (e.status == DiffStatus::RightOnly && e.newNode) {
            const QString val = formatTomlScalar(*e.newNode);
            if (val.isEmpty()) return false;
            appendAfter[secs.at(sIdx).endLine - 1].append(keyName + QStringLiteral(" = ") + val);
        } else {
            return false;
        }
    }

    QStringList outLines;
    if (appendAfter.contains(-1)) outLines.append(appendAfter.value(-1));
    for (int i = 0; i < lines.size(); ++i) {
        if (!deletedLines.contains(i)) outLines.append(lines.at(i));
        if (appendAfter.contains(i)) outLines.append(appendAfter.value(i));
    }
    *out = outLines.join(eol);
    if (hadTrailNl) out->append(eol);
    return true;
}

bool patchMultiDocYaml(const QString& originalText,
                       const Document& originalDoc,
                       const Document& targetDoc,
                       QString* out)
{
    if (!targetDoc.isMultiDocYaml || targetDoc.root.kind != Node::Array) return false;
    QVector<YamlDocSlice> origSlices;
    if (!splitYamlDocuments(originalText, &origSlices)) return false;

    const bool useCrlf = originalText.contains(QStringLiteral("\r\n"));
    const QString eol = useCrlf ? QStringLiteral("\r\n") : QStringLiteral("\n");
    const bool hadTrailNl = originalText.endsWith(QLatin1Char('\n'));

    QVector<Node> origNodes;
    if (originalDoc.isMultiDocYaml && originalDoc.root.kind == Node::Array) {
        origNodes = originalDoc.root.children;
    } else if (originalDoc.ok) {
        origNodes.append(originalDoc.root);
    }

    QVector<YamlDocSlice> outSlices;
    outSlices.reserve(targetDoc.root.children.size());
    QSet<int> usedOrig;
    for (int i = 0; i < targetDoc.root.children.size(); ++i) {
        const Node& tNode = targetDoc.root.children.at(i);
        int matchIdx = -1;
        const QString tKey = yamlDocMatchKey(tNode);
        if (!tKey.isEmpty()) {
            for (int j = 0; j < origNodes.size() && j < origSlices.size(); ++j) {
                if (!usedOrig.contains(j) && yamlDocMatchKey(origNodes.at(j)) == tKey) {
                    matchIdx = j;
                    break;
                }
            }
        }
        if (matchIdx < 0 && i < origNodes.size() && i < origSlices.size() && !usedOrig.contains(i)) {
            matchIdx = i;
        }
        YamlDocSlice slice;
        slice.index = i;
        slice.hasExplicitStart = (i > 0) || (matchIdx >= 0 && origSlices.at(matchIdx).hasExplicitStart);
        slice.hasTrailingNewline = true;
        Document tSingle;
        tSingle.format = textcompare::StructuredFormat::Yaml;
        tSingle.ok = true;
        tSingle.root = tNode;
        if (matchIdx >= 0) {
            usedOrig.insert(matchIdx);
            Document oSingle;
            oSingle.format = textcompare::StructuredFormat::Yaml;
            oSingle.ok = true;
            oSingle.root = origNodes.at(matchIdx);
            QString patchedBody;
            if (patchDocumentText(origSlices.at(matchIdx).rawText, oSingle, tSingle, &patchedBody)) {
                if (patchedBody.endsWith(QStringLiteral("\r\n"))) patchedBody.chop(2);
                else if (patchedBody.endsWith(QLatin1Char('\n'))) patchedBody.chop(1);
                slice.rawText = patchedBody;
            } else {
                return false;
            }
        } else {
            QString serialized;
            if (!serializeYamlDocument(tSingle, &serialized)) return false;
            if (useCrlf) serialized.replace(QLatin1Char('\n'), eol);
            if (serialized.endsWith(eol)) serialized.chop(eol.size());
            slice.rawText = serialized;
        }
        outSlices.append(std::move(slice));
    }
    if (!outSlices.isEmpty()) {
        outSlices.last().hasTrailingNewline = hadTrailNl;
    }
    *out = joinYamlDocumentSlices(outSlices);
    return true;
}

} // namespace

bool patchDocumentText(const QString& originalText,
                       const Document& originalDoc,
                       const Document& targetDoc,
                       QString* out,
                       bool* usedFallback,
                       QString* error)
{
    if (!out) return false;
    if (usedFallback) *usedFallback = false;
    if (!targetDoc.ok) {
        if (error) *error = zh("目标文档未完成结构化解析。");
        return false;
    }

    if (originalDoc.ok && originalDoc.format == targetDoc.format && !originalText.isEmpty()) {
        const DiffResult diff = diffDocuments(originalDoc, targetDoc);
        if (diff.ok && diff.totalLeafDiffs == 0) {
            *out = originalText;
            return true;
        }
        if (diff.ok) {
            QString candidate;
            bool patched = false;
            if (targetDoc.format == textcompare::StructuredFormat::Yaml
                && (originalDoc.isMultiDocYaml || targetDoc.isMultiDocYaml)) {
                patched = patchMultiDocYaml(originalText, originalDoc, targetDoc, &candidate);
            } else {
                QVector<PatchEdit> edits;
                collectMinimalEdits(diff.root, targetDoc, &edits);
                switch (targetDoc.format) {
                case textcompare::StructuredFormat::Json:
                    patched = patchJsonc(originalText, edits, &candidate);
                    break;
                case textcompare::StructuredFormat::Ini:
                    patched = patchIni(originalText, edits, &candidate);
                    break;
                case textcompare::StructuredFormat::Yaml:
                    patched = patchYaml(originalText, edits, &candidate);
                    break;
                case textcompare::StructuredFormat::Toml:
                    patched = patchToml(originalText, edits, &candidate);
                    break;
                default:
                    patched = false;
                    break;
                }
            }
            if (patched) {
                Document verifyDoc;
                if (parseDocument(candidate, targetDoc.format, &verifyDoc)
                    && verifyDoc.ok
                    && diffDocuments(verifyDoc, targetDoc).totalLeafDiffs == 0) {
                    *out = std::move(candidate);
                    return true;
                }
            }
        }
    }

    // Safe fallback to canonical serialization when comments/spans cannot be patched losslessly
    if (usedFallback) *usedFallback = true;
    return serializeDocument(targetDoc, out, error);
}

} // namespace semantic
