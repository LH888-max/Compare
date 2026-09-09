#include "executablereport.h"

#include <QCoreApplication>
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

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) {
        return 1;
    }
    executablecompare::ExecutableCompareResult result;
    result.ok = true;
    result.equal = false;
    result.left.path = QString::fromUtf8("C:/左/a.exe");
    result.right.path = QString::fromUtf8("D:/右/b.exe");
    result.left.fields.insert(QString::fromUtf8("文件版本（固定）"), QStringLiteral("1.0.0.0"));
    result.right.fields.insert(QString::fromUtf8("文件版本（固定）"), QStringLiteral("2.0.0.0"));
    result.left.fields.insert(QString::fromUtf8("文件说明"), QString::fromUtf8("左,\"旧\""));
    result.right.fields.insert(QString::fromUtf8("文件说明"), QString::fromUtf8("右\n新"));
    result.left.fields.insert(QString::fromUtf8("空属性"), QString());

    const QString path = directory.filePath(QStringLiteral("executable-report.csv"));
    QString error;
    int failures = 0;
    failures += !require(executablecompare::saveExecutableReportCsv(path, result, &error),
                         "executable report should save atomically");
    QFile file(path);
    failures += !require(file.open(QIODevice::ReadOnly),
                         "saved executable report should be readable");
    const QByteArray data = file.readAll();
    failures += !require(data.startsWith(QByteArray("\xEF\xBB\xBF", 3)),
                         "executable report should contain a UTF-8 BOM");
    const QString content = QString::fromUtf8(data.constData() + 3, data.size() - 3);
    QString normalized = content;
    normalized.remove(QLatin1Char('\r'));
    failures += !require(content.contains(QString::fromUtf8("文件版本（固定）"))
                         && content.contains(QStringLiteral("1.0.0.0"))
                         && content.contains(QStringLiteral("2.0.0.0"))
                         && content.contains(QString::fromUtf8("\"左,\"\"旧\"\"\""))
                         && normalized.contains(QString::fromUtf8("右\n新"))
                         && content.contains(QString::fromUtf8(
                                "\"空属性\",\"(空)\",\"(缺失)\",\"不同\"")),
                         "executable report should preserve fields and escape CSV values");
    failures += !require(!executablecompare::saveExecutableReportCsv(
                             directory.filePath(QStringLiteral("missing/report.csv")),
                             result,
                             &error)
                         && !error.isEmpty(),
                         "unwritable executable report path should return a diagnostic");
    executablecompare::ExecutableCompareResult invalid;
    failures += !require(!executablecompare::saveExecutableReportCsv(path, invalid, &error),
                         "incomplete executable results should not be exported");

    if (failures == 0) {
        std::cout << "All executable report tests passed" << std::endl;
    }
    return failures == 0 ? 0 : 1;
}
