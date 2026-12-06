#include "folderrename.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAILED: " << message << std::endl;
    }
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    int failures = 0;

    // 1. Filename validation rejects reserved chars, trailing dots/spaces, and Windows device names.
    QString err;
    failures += !require(folderrename::isValidName(QStringLiteral("report_01.txt"), &err),
                         "normal filename should be valid");
    failures += !require(!folderrename::isValidName(QStringLiteral("bad:name.txt"), &err)
                             && err.contains(QStringLiteral("保留字符")),
                         "colon should be rejected with Chinese message");
    failures += !require(!folderrename::isValidName(QStringLiteral("CON.txt"), &err)
                             && err.contains(QStringLiteral("保留设备名")),
                         "Windows device name should be rejected");
    failures += !require(!folderrename::isValidName(QStringLiteral("CON.tar.gz"), &err)
                             && err.contains(QStringLiteral("保留设备名")),
                         "multi-extension Windows device name should be rejected");
    failures += !require(!folderrename::isValidName(QStringLiteral("trail."), &err)
                             && err.contains(QStringLiteral("末尾")),
                         "trailing dot should be rejected");

    // 2. Prefix/suffix/case/regex/numbering preserve extension by default.
    folderrename::Rule rule;
    rule.find = QStringLiteral("draft");
    rule.replace = QStringLiteral("final");
    rule.prefix = QStringLiteral("v2_");
    rule.suffix = QStringLiteral("_ok");
    rule.caseMode = folderrename::CaseMode::Lower;
    rule.addNumber = true;
    rule.startNumber = 1;
    rule.numberWidth = 2;
    const QString renamed = folderrename::applyRule(QStringLiteral("MyDraft.TXT"), rule, 0, &err);
    failures += !require(err.isEmpty() && renamed == QStringLiteral("v2_myfinal_ok_01.TXT"),
                         "stem rule should preserve extension and apply prefix/suffix/case/number");

    folderrename::Rule regexRule;
    regexRule.find = QStringLiteral("^img_(\\d+)$");
    regexRule.replace = QStringLiteral("photo_\\1");
    regexRule.useRegex = true;
    failures += !require(folderrename::applyRule(QStringLiteral("img_42.png"), regexRule, 0, &err)
                             == QStringLiteral("photo_42.png"),
                         "regex capture replacement should work");

    folderrename::Rule badRegex;
    badRegex.find = QStringLiteral("[unclosed");
    badRegex.useRegex = true;
    folderrename::applyRule(QStringLiteral("a.txt"), badRegex, 0, &err);
    failures += !require(err.contains(QStringLiteral("正则表达式无效")),
                         "invalid regex should return Chinese diagnostic");

    // 3. Plan building detects duplicate targets and existing file collisions.
    QTemporaryDir dir;
    if (!require(dir.isValid(), "temp dir should be valid")) return 1;
    const QString leftRoot = dir.filePath(QStringLiteral("left"));
    const QString rightRoot = dir.filePath(QStringLiteral("right"));
    QDir().mkpath(leftRoot);
    QDir().mkpath(rightRoot);
    const QString a = QDir(leftRoot).filePath(QStringLiteral("alpha.txt"));
    const QString b = QDir(leftRoot).filePath(QStringLiteral("beta.txt"));
    const QString taken = QDir(leftRoot).filePath(QStringLiteral("taken.txt"));
    writeFile(a, "1");
    writeFile(b, "2");
    writeFile(taken, "3");

    foldercompare::FolderEntry ea;
    ea.relativePath = QStringLiteral("alpha.txt");
    ea.leftPath = a;
    foldercompare::FolderEntry eb;
    eb.relativePath = QStringLiteral("beta.txt");
    eb.leftPath = b;
    const QVector<foldercompare::FolderEntry> batch = {ea, eb};

    folderrename::Rule dupRule;
    dupRule.find = QStringLiteral(".*");
    dupRule.replace = QStringLiteral("same");
    dupRule.useRegex = true;
    QVector<folderrename::Item> items;
    folderoperation::Plan plan;
    failures += !require(!folderrename::buildPlan(batch, false, leftRoot, rightRoot, dupRule,
                                                  &items, &plan, &err)
                             && err.contains(QStringLiteral("重名冲突")),
                         "duplicate target names must be rejected");

    folderrename::Rule clashRule;
    clashRule.find = QStringLiteral("alpha");
    clashRule.replace = QStringLiteral("taken");
    failures += !require(!folderrename::buildPlan(batch, false, leftRoot, rightRoot, clashRule,
                                                  &items, &plan, &err)
                             && err.contains(QStringLiteral("已存在")),
                         "existing target file collision must be rejected");

    folderrename::Rule okRule;
    okRule.prefix = QStringLiteral("new_");
    failures += !require(folderrename::buildPlan(batch, false, leftRoot, rightRoot, okRule,
                                                 &items, &plan, &err)
                             && plan.operations.size() == 2
                             && plan.operations.at(0).type == folderoperation::RenameFile
                             && plan.operations.at(0).destinationPath.endsWith(QStringLiteral("new_alpha.txt"))
                             && plan.operations.at(1).destinationPath.endsWith(QStringLiteral("new_beta.txt")),
                         "valid batch rename should produce executable RenameFile plan");

    if (failures == 0) {
        std::cout << "All folder rename tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
