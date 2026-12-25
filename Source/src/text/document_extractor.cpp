#include "archivecomparer.h"
#include "atomicdocumentwriter.h"
#include "document_extractor.h"

#include <QByteArray>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>
#include <QXmlStreamReader>

#include <algorithm>

namespace textcompare {
namespace docext {
namespace {

constexpr qint64 kMaxDocFileBytes = 32ll * 1024ll * 1024ll;
constexpr quint64 kMaxTotalZipBytes = 64ull * 1024ull * 1024ull;
constexpr int kMaxExtractedChars = 32 * 1024 * 1024;
constexpr int kMaxZipParts = 2000;

QString text(const char* value) { return QString::fromUtf8(value); }

struct NumberedEntry {
    int number = 0;
    QString path;
};

bool isSafeZipEntryPath(const QString& entryPath)
{
    if (entryPath.isEmpty() || entryPath.startsWith(QLatin1Char('/'))
        || entryPath.contains(QLatin1Char('\\'))) {
        return false;
    }
    const QStringList parts = entryPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        if (part == QLatin1String("..")) return false;
    }
    return true;
}

bool readZipEntriesBounded(const QString& zipPath,
                           const QStringList& entryPaths,
                           QHash<QString, archivecompare::BoundedZipReadItem>* resultsOut,
                           QString* error)
{
    resultsOut->clear();
    if (entryPaths.isEmpty()) return true;

    quint64 remainingBudget = kMaxTotalZipBytes;
    constexpr int kBatchSize = 16;
    for (int offset = 0; offset < entryPaths.size(); offset += kBatchSize) {
        if (remainingBudget == 0) {
            if (error) *error = text("文档压缩包解压总体积超过 64 MiB 安全上限：") + zipPath;
            return false;
        }
        const QStringList batch = entryPaths.mid(offset, kBatchSize);
        const quint64 entryCap = (std::min)(static_cast<quint64>(kMaxDocFileBytes), remainingBudget);
        QHash<QString, archivecompare::BoundedZipReadItem> batchResults;
        QString zipErr;
        if (!archivecompare::readBoundedZipEntries(zipPath, batch, entryCap, &batchResults, &zipErr)) {
            if (error) *error = zipErr;
            return false;
        }
        for (const QString& key : batch) {
            const archivecompare::BoundedZipReadItem item = batchResults.value(key);
            if (!item.oversized && !item.data.isEmpty()) {
                const quint64 sz = static_cast<quint64>(item.data.size());
                if (sz > remainingBudget) {
                    if (error) *error = text("文档压缩包解压总体积超过 64 MiB 安全上限：") + zipPath;
                    return false;
                }
                remainingBudget -= sz;
            }
            resultsOut->insert(key, item);
        }
    }
    return true;
}

bool extractWordXml(const QByteArray& xmlBytes,
                    bool isCommentXml,
                    QString* out,
                    QString* error)
{
    if (xmlBytes.size() > kMaxDocFileBytes) {
        if (error) *error = text("DOCX 正文 XML 超过 32 MiB 安全上限。");
        return false;
    }
    QXmlStreamReader xml(xmlBytes);
    int paragraphDepth = 0;
    int tableRowDepth = 0;
    int tableCellDepth = 0;
    bool cellHasContent = false;
    bool rowHasCell = false;
    bool paraHasText = false;
    QString pendingCommentAuthor;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (out->size() > kMaxExtractedChars) break;
        if (token == QXmlStreamReader::StartElement) {
            const QStringView name = xml.name();
            if (name == u"Fallback" || name == u"del" || name == u"delText"
                || name == u"instrText" || name == u"fldChar" || name == u"pPr"
                || name == u"rPr" || name == u"tblPr" || name == u"tblGrid") {
                xml.skipCurrentElement();
                continue;
            }
            if (name == u"footnote" || name == u"endnote") {
                bool isSeparator = false;
                const auto attrs = xml.attributes();
                for (const QXmlStreamAttribute& attr : attrs) {
                    if (attr.name() == u"type"
                        && (attr.value() == u"separator"
                            || attr.value() == u"continuationSeparator")) {
                        isSeparator = true;
                        break;
                    }
                }
                if (isSeparator) {
                    xml.skipCurrentElement();
                    continue;
                }
            } else if (isCommentXml && name == u"comment") {
                pendingCommentAuthor.clear();
                const auto attrs = xml.attributes();
                for (const QXmlStreamAttribute& attr : attrs) {
                    if (attr.name() == u"author") {
                        pendingCommentAuthor = attr.value().toString().trimmed();
                        break;
                    }
                }
            } else if (name == u"tr") {
                ++tableRowDepth;
                rowHasCell = false;
            } else if (name == u"tc") {
                if (tableRowDepth > 0 && rowHasCell && tableCellDepth == 0) {
                    out->append(QStringLiteral(" | "));
                }
                ++tableCellDepth;
                rowHasCell = true;
                cellHasContent = false;
            } else if (name == u"p") {
                if (tableCellDepth > 0 && cellHasContent) {
                    out->append(QLatin1Char(' '));
                }
                ++paragraphDepth;
                paraHasText = false;
            } else if (name == u"t") {
                const QString chunk = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                if (!chunk.isEmpty()) {
                    if (isCommentXml && !pendingCommentAuthor.isEmpty()) {
                        out->append(pendingCommentAuthor);
                        out->append(QStringLiteral(": "));
                        pendingCommentAuthor.clear();
                    }
                    out->append(chunk);
                    paraHasText = true;
                    if (tableCellDepth > 0) cellHasContent = true;
                }
            } else if (name == u"tab") {
                out->append(QLatin1Char('\t'));
                paraHasText = true;
                if (tableCellDepth > 0) cellHasContent = true;
            } else if (name == u"br" || name == u"cr") {
                out->append(tableCellDepth > 0 ? QLatin1Char(' ') : QLatin1Char('\n'));
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QStringView name = xml.name();
            if (name == u"comment") {
                pendingCommentAuthor.clear();
            } else if (name == u"p" && paragraphDepth > 0) {
                --paragraphDepth;
                if (tableCellDepth == 0 && paragraphDepth == 0) {
                    if (paraHasText || !out->endsWith(QLatin1Char('\n'))) {
                        out->append(QLatin1Char('\n'));
                    }
                }
            } else if (name == u"tc" && tableCellDepth > 0) {
                --tableCellDepth;
            } else if (name == u"tr" && tableRowDepth > 0) {
                --tableRowDepth;
                if (tableRowDepth == 0 && !out->endsWith(QLatin1Char('\n'))) {
                    out->append(QLatin1Char('\n'));
                }
            }
        }
    }
    if (xml.hasError()) {
        if (error) *error = text("解析 DOCX 正文 XML 失败：") + xml.errorString();
        return false;
    }
    return true;
}

bool extractDrawingMlXml(const QByteArray& xmlBytes,
                         bool isNotes,
                         QString* out,
                         QString* error)
{
    if (xmlBytes.size() > kMaxDocFileBytes) {
        if (error) *error = text("PPTX 幻灯片 XML 超过 32 MiB 安全上限。");
        return false;
    }
    QXmlStreamReader xml(xmlBytes);
    int paragraphDepth = 0;
    int tableRowDepth = 0;
    int tableCellDepth = 0;
    int shapeDepth = 0;
    int skipShapeAtDepth = 0;
    bool cellHasContent = false;
    bool rowHasCell = false;
    bool paraHasText = false;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (out->size() > kMaxExtractedChars) break;
        if (token == QXmlStreamReader::StartElement) {
            const QStringView name = xml.name();
            if (name == u"Fallback" || name == u"pPr" || name == u"rPr"
                || name == u"tblPr" || name == u"tblGrid" || name == u"extLst"
                || name == u"spPr" || name == u"grpSpPr" || name == u"blipFill"
                || name == u"style" || name == u"bg") {
                xml.skipCurrentElement();
                continue;
            }
            if (isNotes && name == u"sp") {
                ++shapeDepth;
                continue;
            }
            if (isNotes && shapeDepth > 0 && skipShapeAtDepth == 0 && name == u"ph") {
                const auto attrs = xml.attributes();
                for (const QXmlStreamAttribute& attr : attrs) {
                    if (attr.name() == u"type"
                        && (attr.value() == u"sldNum" || attr.value() == u"sldImg"
                            || attr.value() == u"hdr" || attr.value() == u"ftr"
                            || attr.value() == u"dt")) {
                        skipShapeAtDepth = shapeDepth;
                        break;
                    }
                }
                continue;
            }
            if (skipShapeAtDepth > 0) continue;

            if (name == u"tr") {
                ++tableRowDepth;
                rowHasCell = false;
            } else if (name == u"tc") {
                if (tableRowDepth > 0 && rowHasCell && tableCellDepth == 0) {
                    out->append(QStringLiteral(" | "));
                }
                ++tableCellDepth;
                rowHasCell = true;
                cellHasContent = false;
            } else if (name == u"p") {
                if (tableCellDepth > 0 && cellHasContent) {
                    out->append(QLatin1Char(' '));
                }
                ++paragraphDepth;
                paraHasText = false;
            } else if (name == u"t") {
                const QString chunk = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                if (!chunk.isEmpty()) {
                    out->append(chunk);
                    paraHasText = true;
                    if (tableCellDepth > 0) cellHasContent = true;
                }
            } else if (name == u"tab") {
                out->append(QLatin1Char('\t'));
                paraHasText = true;
                if (tableCellDepth > 0) cellHasContent = true;
            } else if (name == u"br") {
                out->append(tableCellDepth > 0 ? QLatin1Char(' ') : QLatin1Char('\n'));
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QStringView name = xml.name();
            if (isNotes && name == u"sp" && shapeDepth > 0) {
                if (skipShapeAtDepth == shapeDepth) skipShapeAtDepth = 0;
                --shapeDepth;
                continue;
            }
            if (skipShapeAtDepth > 0) continue;

            if (name == u"p" && paragraphDepth > 0) {
                --paragraphDepth;
                if (tableCellDepth == 0 && paragraphDepth == 0 && paraHasText) {
                    out->append(QLatin1Char('\n'));
                }
            } else if (name == u"tc" && tableCellDepth > 0) {
                --tableCellDepth;
            } else if (name == u"tr" && tableRowDepth > 0) {
                --tableRowDepth;
                if (tableRowDepth == 0 && !out->endsWith(QLatin1Char('\n'))) {
                    out->append(QLatin1Char('\n'));
                }
            }
        }
    }
    if (xml.hasError()) {
        if (error) *error = text("解析 PPTX 幻灯片 XML 失败：") + xml.errorString();
        return false;
    }
    return true;
}

QString resolveNotesSlideFromRels(const QByteArray& relsXmlBytes)
{
    if (relsXmlBytes.isEmpty() || relsXmlBytes.size() > 1024 * 1024) return QString();
    QXmlStreamReader xml(relsXmlBytes);
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement || xml.name() != u"Relationship") {
            continue;
        }
        QString typeVal;
        QString targetVal;
        const auto attrs = xml.attributes();
        for (const QXmlStreamAttribute& attr : attrs) {
            if (attr.name() == u"Type") typeVal = attr.value().toString();
            else if (attr.name() == u"Target") targetVal = attr.value().toString();
        }
        if (!typeVal.endsWith(QLatin1String("/notesSlide"), Qt::CaseInsensitive)
            || targetVal.isEmpty()) {
            continue;
        }
        QString norm = targetVal;
        norm.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (norm.startsWith(QLatin1Char('/'))) {
            norm.remove(0, 1);
        } else {
            QStringList resolved = {QStringLiteral("ppt"), QStringLiteral("slides")};
            const QStringList parts = norm.split(QLatin1Char('/'), Qt::SkipEmptyParts);
            for (const QString& seg : parts) {
                if (seg == QLatin1String(".")) continue;
                if (seg == QLatin1String("..")) {
                    if (resolved.isEmpty()) return QString();
                    resolved.removeLast();
                } else {
                    resolved.append(seg);
                }
            }
            norm = resolved.join(QLatin1Char('/'));
        }
        if (isSafeZipEntryPath(norm)) return norm;
    }
    return QString();
}

bool extractOdtContentXml(const QByteArray& xmlBytes, QString* out, QString* error)
{
    if (xmlBytes.size() > kMaxDocFileBytes) {
        if (error) *error = text("ODT 正文 content.xml 超过 32 MiB 安全上限。");
        return false;
    }
    QXmlStreamReader xml(xmlBytes);
    int textBlockDepth = 0;
    int tableRowDepth = 0;
    int tableCellDepth = 0;
    int listDepth = 0;
    QVector<bool> listItemNeedsBullet;
    bool cellHasContent = false;
    bool rowHasCell = false;
    bool paraHasText = false;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (out->size() > kMaxExtractedChars) break;
        if (token == QXmlStreamReader::StartElement) {
            const QStringView name = xml.name();
            if (name == u"automatic-styles" || name == u"font-face-decls"
                || name == u"scripts" || name == u"forms"
                || name == u"tracked-changes" || name == u"sequence-decls"
                || name == u"user-field-decls" || name == u"variable-decls"
                || name == u"binary-data" || name == u"note-citation") {
                xml.skipCurrentElement();
                continue;
            }
            if (name == u"list") {
                ++listDepth;
            } else if (name == u"list-item") {
                if (listItemNeedsBullet.size() < 64) {
                    listItemNeedsBullet.append(true);
                }
            } else if (name == u"table-row") {
                ++tableRowDepth;
                rowHasCell = false;
            } else if (name == u"table-cell") {
                if (tableRowDepth > 0 && rowHasCell && tableCellDepth == 0) {
                    out->append(QStringLiteral(" | "));
                }
                ++tableCellDepth;
                rowHasCell = true;
                cellHasContent = false;
            } else if (name == u"p" || name == u"h") {
                if (tableCellDepth > 0 && cellHasContent && textBlockDepth == 0) {
                    out->append(QLatin1Char(' '));
                } else if (tableCellDepth == 0 && textBlockDepth == 0
                           && !listItemNeedsBullet.isEmpty() && listItemNeedsBullet.last()) {
                    const int indent = (std::max)(0, (std::min)(listDepth - 1, 8)) * 2;
                    if (indent > 0) out->append(QString(indent, QLatin1Char(' ')));
                    out->append(QStringLiteral("- "));
                    listItemNeedsBullet.last() = false;
                }
                ++textBlockDepth;
                paraHasText = false;
            } else if (textBlockDepth > 0 && name == u"s") {
                int count = 1;
                const auto attrs = xml.attributes();
                for (const QXmlStreamAttribute& attr : attrs) {
                    if (attr.name() == u"c") {
                        bool ok = false;
                        const int parsed = attr.value().toInt(&ok);
                        if (ok && parsed > 0) count = (std::min)(parsed, 256);
                        break;
                    }
                }
                out->append(QString(count, QLatin1Char(' ')));
                paraHasText = true;
                if (tableCellDepth > 0) cellHasContent = true;
            } else if (textBlockDepth > 0 && name == u"tab") {
                out->append(QLatin1Char('\t'));
                paraHasText = true;
                if (tableCellDepth > 0) cellHasContent = true;
            } else if (textBlockDepth > 0 && name == u"line-break") {
                out->append(tableCellDepth > 0 ? QLatin1Char(' ') : QLatin1Char('\n'));
                paraHasText = true;
                if (tableCellDepth > 0) cellHasContent = true;
            }
        } else if (token == QXmlStreamReader::Characters && textBlockDepth > 0) {
            QString chunk = xml.text().toString();
            chunk.replace(QLatin1Char('\r'), QLatin1Char(' '));
            chunk.replace(QLatin1Char('\n'), QLatin1Char(' '));
            if (!chunk.isEmpty()) {
                out->append(chunk);
                paraHasText = true;
                if (tableCellDepth > 0) cellHasContent = true;
            }
        } else if (token == QXmlStreamReader::EndElement) {
            const QStringView name = xml.name();
            if ((name == u"p" || name == u"h") && textBlockDepth > 0) {
                --textBlockDepth;
                if (tableCellDepth == 0 && textBlockDepth == 0) {
                    if (paraHasText || !out->endsWith(QLatin1Char('\n'))) {
                        out->append(QLatin1Char('\n'));
                    }
                }
            } else if (name == u"table-cell" && tableCellDepth > 0) {
                --tableCellDepth;
            } else if (name == u"table-row" && tableRowDepth > 0) {
                --tableRowDepth;
                if (tableRowDepth == 0 && !out->endsWith(QLatin1Char('\n'))) {
                    out->append(QLatin1Char('\n'));
                }
            } else if (name == u"list-item" && !listItemNeedsBullet.isEmpty()) {
                listItemNeedsBullet.removeLast();
            } else if (name == u"list" && listDepth > 0) {
                --listDepth;
            }
        }
    }
    if (xml.hasError()) {
        if (error) *error = text("解析 ODT 正文 XML 失败：") + xml.errorString();
        return false;
    }
    return true;
}

void appendLabeledSection(QString* out, const QString& label, const QString& body)
{
    const QString trimmed = body.trimmed();
    if (trimmed.isEmpty()) return;
    if (!out->isEmpty() && !out->endsWith(QLatin1Char('\n'))) {
        out->append(QLatin1Char('\n'));
    }
    out->append(label);
    out->append(QLatin1Char('\n'));
    out->append(body);
    if (!out->endsWith(QLatin1Char('\n'))) {
        out->append(QLatin1Char('\n'));
    }
}

} // namespace

bool extractDocxText(const QString& path, QString* textOut, QString* error)
{
    if (!textOut) {
        if (error) *error = text("DOCX 提取输出目标为空。");
        return false;
    }
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0 || fi.size() > kMaxDocFileBytes) {
        if (error) *error = text("DOCX 文档不存在或超过 32 MiB 读取上限：") + path;
        return false;
    }
    QVector<archivecompare::ArchiveEntry> zipList;
    QString listErr;
    if (!archivecompare::listArchiveEntryMetadata(path, &zipList, &listErr)) {
        if (error) *error = text("无法打开 DOCX 文档（不是有效的 ZIP/OOXML 包）：") + path;
        return false;
    }

    static const QRegularExpression headerRe(QStringLiteral("^word/header(\\d*)\\.xml$"),
                                             QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression footerRe(QStringLiteral("^word/footer(\\d*)\\.xml$"),
                                             QRegularExpression::CaseInsensitiveOption);
    QString docXmlPath;
    QString footnotesPath;
    QString endnotesPath;
    QString commentsPath;
    QVector<NumberedEntry> headers;
    QVector<NumberedEntry> footers;

    for (const archivecompare::ArchiveEntry& entry : std::as_const(zipList)) {
        if (entry.directory || !isSafeZipEntryPath(entry.path)) continue;
        const QString lower = entry.path.toLower();
        if (lower == QLatin1String("word/document.xml")) {
            docXmlPath = entry.path;
        } else if (lower == QLatin1String("word/footnotes.xml")) {
            footnotesPath = entry.path;
        } else if (lower == QLatin1String("word/endnotes.xml")) {
            endnotesPath = entry.path;
        } else if (lower == QLatin1String("word/comments.xml")) {
            commentsPath = entry.path;
        } else if (const auto hm = headerRe.match(entry.path); hm.hasMatch()) {
            if (headers.size() < kMaxZipParts) {
                headers.append({hm.captured(1).toInt(), entry.path});
            }
        } else if (const auto fm = footerRe.match(entry.path); fm.hasMatch()) {
            if (footers.size() < kMaxZipParts) {
                footers.append({fm.captured(1).toInt(), entry.path});
            }
        }
    }
    if (docXmlPath.isEmpty()) {
        if (error) *error = text("DOCX 文档缺少 word/document.xml 正文内容：") + path;
        return false;
    }

    auto numLess = [](const NumberedEntry& a, const NumberedEntry& b) {
        return a.number != b.number ? (a.number < b.number) : (a.path < b.path);
    };
    std::sort(headers.begin(), headers.end(), numLess);
    std::sort(footers.begin(), footers.end(), numLess);

    QStringList wanted;
    wanted.append(docXmlPath);
    for (const NumberedEntry& h : std::as_const(headers)) wanted.append(h.path);
    for (const NumberedEntry& f : std::as_const(footers)) wanted.append(f.path);
    if (!footnotesPath.isEmpty()) wanted.append(footnotesPath);
    if (!endnotesPath.isEmpty()) wanted.append(endnotesPath);
    if (!commentsPath.isEmpty()) wanted.append(commentsPath);

    QHash<QString, archivecompare::BoundedZipReadItem> entries;
    QString zipErr;
    if (!readZipEntriesBounded(path, wanted, &entries, &zipErr)) {
        if (error) {
            *error = zipErr.isEmpty()
                ? (text("无法打开 DOCX 文档（不是有效的 ZIP/OOXML 包）：") + path)
                : zipErr;
        }
        return false;
    }

    const archivecompare::BoundedZipReadItem docItem = entries.value(docXmlPath);
    if (docItem.oversized) {
        if (error) *error = text("DOCX 正文解压体积超过 32 MiB 读取上限：") + path;
        return false;
    }
    if (docItem.data.isEmpty()) {
        if (error) *error = text("DOCX 文档缺少 word/document.xml 正文内容：") + path;
        return false;
    }

    QString bodyOut;
    bodyOut.reserve(docItem.data.size() / 3);
    if (!extractWordXml(docItem.data, false, &bodyOut, error)) return false;

    QString headerText;
    for (const NumberedEntry& h : std::as_const(headers)) {
        const auto item = entries.value(h.path);
        if (!item.oversized && !item.data.isEmpty()) {
            QString part;
            if (extractWordXml(item.data, false, &part, nullptr) && !part.trimmed().isEmpty()) {
                headerText.append(part);
                if (!headerText.endsWith(QLatin1Char('\n'))) headerText.append(QLatin1Char('\n'));
            }
        }
    }

    QString out;
    out.reserve(bodyOut.size() + headerText.size() + 256);
    if (!headerText.trimmed().isEmpty()) {
        appendLabeledSection(&out, text("[页眉]"), headerText);
    }
    out.append(bodyOut);

    QString footerText;
    for (const NumberedEntry& f : std::as_const(footers)) {
        const auto item = entries.value(f.path);
        if (!item.oversized && !item.data.isEmpty()) {
            QString part;
            if (extractWordXml(item.data, false, &part, nullptr) && !part.trimmed().isEmpty()) {
                footerText.append(part);
                if (!footerText.endsWith(QLatin1Char('\n'))) footerText.append(QLatin1Char('\n'));
            }
        }
    }
    if (!footerText.trimmed().isEmpty()) {
        appendLabeledSection(&out, text("[页脚]"), footerText);
    }

    if (!footnotesPath.isEmpty()) {
        const auto item = entries.value(footnotesPath);
        if (!item.oversized && !item.data.isEmpty()) {
            QString part;
            if (extractWordXml(item.data, false, &part, nullptr) && !part.trimmed().isEmpty()) {
                appendLabeledSection(&out, text("[脚注]"), part);
            }
        }
    }
    if (!endnotesPath.isEmpty()) {
        const auto item = entries.value(endnotesPath);
        if (!item.oversized && !item.data.isEmpty()) {
            QString part;
            if (extractWordXml(item.data, false, &part, nullptr) && !part.trimmed().isEmpty()) {
                appendLabeledSection(&out, text("[尾注]"), part);
            }
        }
    }
    if (!commentsPath.isEmpty()) {
        const auto item = entries.value(commentsPath);
        if (!item.oversized && !item.data.isEmpty()) {
            QString part;
            if (extractWordXml(item.data, true, &part, nullptr) && !part.trimmed().isEmpty()) {
                appendLabeledSection(&out, text("[批注]"), part);
            }
        }
    }

    if (out.trimmed().isEmpty()) {
        if (error) *error = text("DOCX 文档未能提取到可比较的文本内容。");
        return false;
    }
    *textOut = out;
    return true;
}

bool extractPptxText(const QString& path, QString* textOut, QString* error)
{
    if (!textOut) {
        if (error) *error = text("PPTX 提取输出目标为空。");
        return false;
    }
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0 || fi.size() > kMaxDocFileBytes) {
        if (error) *error = text("PPTX 演示文稿不存在或超过 32 MiB 读取上限：") + path;
        return false;
    }
    QVector<archivecompare::ArchiveEntry> zipList;
    QString listErr;
    if (!archivecompare::listArchiveEntryMetadata(path, &zipList, &listErr)) {
        if (error) *error = text("无法打开 PPTX 演示文稿（不是有效的 ZIP/OOXML 包）：") + path;
        return false;
    }

    static const QRegularExpression slideRe(QStringLiteral("^ppt/slides/slide(\\d+)\\.xml$"),
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression slideRelsRe(
        QStringLiteral("^ppt/slides/_rels/slide(\\d+)\\.xml\\.rels$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression notesRe(
        QStringLiteral("^ppt/notesSlides/notesSlide(\\d+)\\.xml$"),
        QRegularExpression::CaseInsensitiveOption);

    QVector<NumberedEntry> slides;
    QHash<int, QString> slideRelsByNum;
    QHash<int, QString> notesByNum;
    QHash<QString, QString> notesCanonicalPath;

    for (const archivecompare::ArchiveEntry& entry : std::as_const(zipList)) {
        if (entry.directory || !isSafeZipEntryPath(entry.path)) continue;
        if (const auto sm = slideRe.match(entry.path); sm.hasMatch()) {
            if (slides.size() >= kMaxZipParts) {
                if (error) *error = text("PPTX 幻灯片数量超过 2000 页安全上限：") + path;
                return false;
            }
            slides.append({sm.captured(1).toInt(), entry.path});
        } else if (const auto rm = slideRelsRe.match(entry.path); rm.hasMatch()) {
            slideRelsByNum.insert(rm.captured(1).toInt(), entry.path);
        } else if (const auto nm = notesRe.match(entry.path); nm.hasMatch()) {
            notesByNum.insert(nm.captured(1).toInt(), entry.path);
            notesCanonicalPath.insert(entry.path.toLower(), entry.path);
        }
    }
    if (slides.isEmpty()) {
        if (error) *error = text("PPTX 演示文稿缺少幻灯片内容（ppt/slides/slide*.xml）：") + path;
        return false;
    }

    std::sort(slides.begin(), slides.end(), [](const NumberedEntry& a, const NumberedEntry& b) {
        return a.number != b.number ? (a.number < b.number) : (a.path < b.path);
    });

    QStringList wanted;
    wanted.reserve(slides.size() * 2 + slideRelsByNum.size());
    for (const NumberedEntry& s : std::as_const(slides)) {
        wanted.append(s.path);
        const QString relPath = slideRelsByNum.value(s.number);
        if (!relPath.isEmpty()) wanted.append(relPath);
    }
    for (auto it = notesByNum.constBegin(); it != notesByNum.constEnd(); ++it) {
        wanted.append(it.value());
    }

    QHash<QString, archivecompare::BoundedZipReadItem> entries;
    QString zipErr;
    if (!readZipEntriesBounded(path, wanted, &entries, &zipErr)) {
        if (error) {
            *error = zipErr.isEmpty()
                ? (text("无法读取 PPTX 演示文稿内部条目：") + path)
                : zipErr;
        }
        return false;
    }

    QString out;
    bool hasAnyContent = false;
    for (const NumberedEntry& slide : std::as_const(slides)) {
        if (out.size() >= kMaxExtractedChars) break;
        const auto slideItem = entries.value(slide.path);
        if (slideItem.oversized) {
            if (error) *error = text("PPTX 幻灯片解压体积超过 32 MiB 读取上限：") + path;
            return false;
        }
        if (slideItem.data.isEmpty()) {
            if (error) *error = text("PPTX 幻灯片条目内容损坏或为空：") + slide.path;
            return false;
        }
        QString slideBody;
        if (!extractDrawingMlXml(slideItem.data, false, &slideBody, error)) return false;

        QString notesPath;
        const QString relPath = slideRelsByNum.value(slide.number);
        if (!relPath.isEmpty()) {
            const auto relItem = entries.value(relPath);
            if (!relItem.oversized && !relItem.data.isEmpty()) {
                const QString resolved = resolveNotesSlideFromRels(relItem.data);
                if (!resolved.isEmpty()) {
                    notesPath = notesCanonicalPath.value(resolved.toLower(), resolved);
                }
            }
        } else if (slideRelsByNum.isEmpty()) {
            notesPath = notesByNum.value(slide.number);
        }

        QString notesBody;
        if (!notesPath.isEmpty()) {
            const auto notesItem = entries.value(notesPath);
            if (!notesItem.oversized && !notesItem.data.isEmpty()) {
                extractDrawingMlXml(notesItem.data, true, &notesBody, nullptr);
            }
        }

        if (slideBody.trimmed().isEmpty() && notesBody.trimmed().isEmpty()) continue;
        hasAnyContent = true;
        if (!out.isEmpty() && !out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
        out.append(text("=== 幻灯片 %1 ===\n").arg(slide.number));
        if (!slideBody.trimmed().isEmpty()) {
            out.append(slideBody);
            if (!out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
        }
        if (!notesBody.trimmed().isEmpty()) {
            out.append(text("[备注]\n"));
            out.append(notesBody);
            if (!out.endsWith(QLatin1Char('\n'))) out.append(QLatin1Char('\n'));
        }
    }

    if (!hasAnyContent || out.trimmed().isEmpty()) {
        if (error) *error = text("PPTX 演示文稿未能提取到可比较的文本内容。");
        return false;
    }
    *textOut = out;
    return true;
}

bool extractOdtText(const QString& path, QString* textOut, QString* error)
{
    if (!textOut) {
        if (error) *error = text("ODT 提取输出目标为空。");
        return false;
    }
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile() || fi.size() <= 0 || fi.size() > kMaxDocFileBytes) {
        if (error) *error = text("ODT 文档不存在或超过 32 MiB 读取上限：") + path;
        return false;
    }
    QHash<QString, archivecompare::BoundedZipReadItem> entries;
    QString zipErr;
    if (!archivecompare::readBoundedZipEntries(
            path,
            {QStringLiteral("content.xml")},
            static_cast<quint64>(kMaxDocFileBytes),
            &entries,
            &zipErr)) {
        if (error) *error = text("无法打开 ODT 文档（不是有效的 ZIP/ODF 包）：") + path;
        return false;
    }
    const archivecompare::BoundedZipReadItem contentItem = entries.value(QStringLiteral("content.xml"));
    if (contentItem.oversized) {
        if (error) *error = text("ODT 正文解压体积超过 32 MiB 读取上限：") + path;
        return false;
    }
    if (contentItem.data.isEmpty()) {
        if (error) *error = text("ODT 文档缺少 content.xml 正文内容：") + path;
        return false;
    }

    QString out;
    out.reserve(contentItem.data.size() / 3);
    if (!extractOdtContentXml(contentItem.data, &out, error)) return false;
    if (out.trimmed().isEmpty()) {
        if (error) *error = text("ODT 文档未能提取到可比较的文本内容。");
        return false;
    }
    *textOut = out;
    return true;
}

} // namespace docext
} // namespace textcompare
