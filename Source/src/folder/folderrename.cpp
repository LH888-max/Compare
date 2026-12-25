#include "folderrename.h"

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace folderrename {
namespace {

QString text(const char* utf8)
{
    return QString::fromUtf8(utf8);
}

bool isReservedDeviceName(const QString& baseName)
{
    const QString upper = baseName.toUpper();
    if (upper == QLatin1String("CON") || upper == QLatin1String("PRN")
        || upper == QLatin1String("AUX") || upper == QLatin1String("NUL")) {
        return true;
    }
    if (upper.size() == 4
        && (upper.startsWith(QLatin1String("COM")) || upper.startsWith(QLatin1String("LPT")))
        && upper.at(3) >= QLatin1Char('1') && upper.at(3) <= QLatin1Char('9')) {
        return true;
    }
    return false;
}

void splitName(const QString& fileName, QString* stem, QString* ext)
{
    const int dot = fileName.lastIndexOf(QLatin1Char('.'));
    if (dot > 0 && dot < fileName.size() - 1) {
        *stem = fileName.left(dot);
        *ext = fileName.mid(dot);
    } else {
        *stem = fileName;
        *ext = QString();
    }
}

QString applyCase(const QString& value, CaseMode mode)
{
    if (mode == CaseMode::Lower) return value.toLower();
    if (mode == CaseMode::Upper) return value.toUpper();
    return value;
}

} // namespace

bool isValidName(const QString& name, QString* error)
{
    if (name.isEmpty()) {
        if (error) *error = text("新文件名不能为空。");
        return false;
    }
    if (name == QLatin1String(".") || name == QLatin1String("..")) {
        if (error) *error = text("新文件名不能为 . 或 ..。");
        return false;
    }
    if (name.endsWith(QLatin1Char(' ')) || name.endsWith(QLatin1Char('.'))) {
        if (error) *error = text("文件名末尾不能包含空格或英文句点。");
        return false;
    }
    static const QString forbidden = QStringLiteral("/\\:*?\"<>|");
    for (QChar ch : name) {
        if (ch.unicode() < 32 || forbidden.contains(ch)) {
            if (error) *error = text("文件名包含 Windows 保留字符或控制字符。");
            return false;
        }
    }
    const int firstDot = name.indexOf(QLatin1Char('.'));
    const QString firstStem = (firstDot >= 0 ? name.left(firstDot) : name).trimmed();
    if (isReservedDeviceName(firstStem)) {
        if (error) *error = text("文件名不能使用 Windows 保留设备名。");
        return false;
    }
    return true;
}

QString applyRule(const QString& oldName,
                  const Rule& rule,
                  int sequenceIndex,
                  QString* error)
{
    if (error) error->clear();
    QString target;
    QString ext;
    if (rule.includeExt) {
        target = oldName;
    } else {
        splitName(oldName, &target, &ext);
    }

    if (!rule.find.isEmpty()) {
        if (rule.useRegex) {
            QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
            if (!rule.caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
            const QRegularExpression rx(rule.find, opts);
            if (!rx.isValid()) {
                if (error) *error = text("正则表达式无效：") + rx.errorString();
                return oldName;
            }
            target.replace(rx, rule.replace);
        } else {
            target.replace(rule.find, rule.replace,
                           rule.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
        }
    }

    target = rule.prefix + target + rule.suffix;
    if (rule.addNumber) {
        const int width = qBound(1, rule.numberWidth, 8);
        const int num = rule.startNumber + sequenceIndex;
        target += QStringLiteral("_%1").arg(num, width, 10, QLatin1Char('0'));
    }
    target = applyCase(target, rule.caseMode);
    return rule.includeExt ? target : (target + ext);
}

bool buildPlan(const QVector<foldercompare::FolderEntry>& entries,
               bool onRight,
               const QString& leftRoot,
               const QString& rightRoot,
               const Rule& rule,
               QVector<Item>* items,
               folderoperation::Plan* plan,
               QString* error)
{
    if (items) items->clear();
    if (plan) {
        *plan = folderoperation::Plan();
        plan->leftRoot = leftRoot;
        plan->rightRoot = rightRoot;
    }
    if (error) error->clear();

    QVector<Item> built;
    QSet<QString> seenTargets;
    QString firstError;
    int seq = 0;

    for (const foldercompare::FolderEntry& entry : entries) {
        if (entry.isDirectory) continue;
        const QString source = onRight ? entry.rightPath : entry.leftPath;
        if (source.isEmpty()) continue;

        const QFileInfo srcInfo(source);
        Item item;
        item.sourcePath = source;
        item.relativePath = entry.relativePath;
        item.oldName = srcInfo.fileName();

        QString ruleError;
        item.newName = applyRule(item.oldName, rule, seq++, &ruleError);
        item.destinationPath = srcInfo.dir().filePath(item.newName);
        item.changed = (item.newName != item.oldName);

        if (!ruleError.isEmpty()) {
            item.error = ruleError;
        } else if (item.changed) {
            QString nameError;
            if (!isValidName(item.newName, &nameError)) {
                item.error = nameError;
            } else {
                const QString targetKey = QDir::cleanPath(item.destinationPath).toLower();
                const QString sourceKey = QDir::cleanPath(item.sourcePath).toLower();
                if (seenTargets.contains(targetKey)) {
                    item.error = text("与其他待重命名项产生重名冲突。");
                } else if (targetKey != sourceKey && QFileInfo::exists(item.destinationPath)) {
                    item.error = text("目标文件已存在，不会覆盖。");
                } else {
                    seenTargets.insert(targetKey);
                }
            }
        }
        if (item.error.isEmpty()) {
            const QString effectiveKey = QDir::cleanPath(
                item.changed ? item.destinationPath : item.sourcePath).toLower();
            if (!item.changed) {
                if (seenTargets.contains(effectiveKey)) {
                    item.error = text("与本批重命名目标产生重名冲突。");
                } else {
                    seenTargets.insert(effectiveKey);
                }
            }
        }
        if (!item.error.isEmpty() && firstError.isEmpty()) {
            firstError = item.relativePath + text("：") + item.error;
        }
        built.append(item);
    }

    if (items) *items = built;
    if (built.isEmpty()) {
        if (error) *error = text("所选结果在指定侧没有可重命名的普通文件。");
        return false;
    }
    if (!firstError.isEmpty()) {
        if (error) *error = firstError;
        return false;
    }

    int changedCount = 0;
    for (const Item& item : built) {
        if (!item.changed) continue;
        ++changedCount;
        if (plan) {
            folderoperation::Operation op;
            op.type = folderoperation::RenameFile;
            op.sourcePath = item.sourcePath;
            op.destinationPath = item.destinationPath;
            op.relativePath = item.relativePath;
            plan->operations.append(op);
        }
    }
    if (changedCount == 0) {
        if (error) *error = text("当前规则未产生任何文件名变化。");
        return false;
    }
    return true;
}

} // namespace folderrename
