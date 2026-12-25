#ifndef BFC_FOLDERALIGNOVERRIDE_H
#define BFC_FOLDERALIGNOVERRIDE_H

#include <QJsonArray>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

namespace foldercompare {

struct AlignmentOverrideRule {
    QString leftPattern;
    QString rightTemplate;
    bool useRegex = true;
    bool enabled = true;
};

struct CompiledAlignmentRule {
    QRegularExpression regex;
    QString rightTemplate;
    bool matchFullPath = false;
};

class AlignmentOverrideMatcher {
public:
    bool compile(const QVector<AlignmentOverrideRule>& rules, QString* error = nullptr);
    bool isEmpty() const { return compiled_.isEmpty(); }
    int ruleCount() const { return compiled_.size(); }

    // Given a left-side relative path (using '/' separators), returns the mapped
    // expected right-side relative path if any enabled rule matches; otherwise empty.
    QString mapLeftPath(const QString& leftRelPath) const;

private:
    QVector<CompiledAlignmentRule> compiled_;
};

QString expandCaptureTemplate(const QString& tpl, const QRegularExpressionMatch& match);
QJsonArray alignmentRulesToJson(const QVector<AlignmentOverrideRule>& rules);
QVector<AlignmentOverrideRule> alignmentRulesFromJson(const QJsonArray& array);
QStringList serializeAlignmentRules(const QVector<AlignmentOverrideRule>& rules);
QVector<AlignmentOverrideRule> parseAlignmentRules(const QStringList& serialized);
QVector<AlignmentOverrideRule> builtinAlignmentPresets();

} // namespace foldercompare

#endif // BFC_FOLDERALIGNOVERRIDE_H
