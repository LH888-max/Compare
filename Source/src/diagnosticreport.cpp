#include "diagnosticreport.h"

#include "appversion.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QGuiApplication>
#include <QLocale>
#include <QSaveFile>
#include <QScreen>
#include <QStringConverter>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

QString screenText()
{
    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen) {
        return text("不可用");
    }
    return text("%1x%2，逻辑 DPI %3")
        .arg(screen->size().width())
        .arg(screen->size().height())
        .arg(screen->logicalDotsPerInch(), 0, 'f', 1);
}

} // namespace

namespace diagnostics {

QString reportText()
{
    return text("Compare 诊断报告\n"
                "报告格式版本：1\n"
                "生成时间：%1\n"
                "软件版本：%2\n"
                "主版本：%3\n"
                "次版本：%4\n"
                "构建号：%5\n"
                "本 EXE 编译时间：%6\n"
                "作者：%7\n"
                "Qt 运行库：%8\n"
                "操作系统：%9\n"
                "内核：%10 %11\n"
                "运行架构：%12\n"
                "构建架构：%13\n"
                "进程位数：%14\n"
                "系统区域：%15\n"
                "逻辑处理器：%16\n"
                "主屏幕：%17\n"
                "\n"
                "隐私边界：本报告不包含输入文件路径、文件内容、差异内容或报告内容；软件不会自动上传本报告。\n"
                "运行事件日志：当前版本不在后台自动采集或写入持久化事件日志。\n"
                "\n"
                "请由测试人员补充：\n"
                "测试编号：\n"
                "测试场景：\n"
                "CPU 型号：\n"
                "物理内存：\n"
                "左侧磁盘型号/接口/文件系统：\n"
                "右侧磁盘型号/接口/文件系统：\n"
                "文件大小（请注明 GB 或 GiB）：\n"
                "差异分布与数量：\n"
                "冷缓存/热缓存：\n"
                "开始时间：\n"
                "结束时间：\n"
                "总耗时：\n"
                "峰值内存：\n"
                "结果与退出状态：\n"
                "复现步骤及备注：\n")
        .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs))
        .arg(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION))
        .arg(BINARY_FILE_COMPARER_VERSION_MAJOR)
        .arg(QStringLiteral("%1.%2").arg(BINARY_FILE_COMPARER_VERSION_MINOR).arg(BINARY_FILE_COMPARER_VERSION_PATCH))
        .arg(QString::fromLatin1(BINARY_FILE_COMPARER_BUILD))
        .arg(QString::fromLatin1(BINARY_FILE_COMPARER_COMPILED_AT))
        .arg(text(BINARY_FILE_COMPARER_AUTHOR))
        .arg(QString::fromLatin1(qVersion()))
        .arg(QSysInfo::prettyProductName())
        .arg(QSysInfo::kernelType())
        .arg(QSysInfo::kernelVersion())
        .arg(QSysInfo::currentCpuArchitecture())
        .arg(QSysInfo::buildCpuArchitecture())
        .arg(sizeof(void*) * 8)
        .arg(QLocale::system().name())
        .arg(QThread::idealThreadCount())
        .arg(screenText());
}

bool saveReport(const QString& path, QString* error)
{
    if (path.trimmed().isEmpty()) {
        if (error) {
            *error = text("诊断报告路径不能为空。");
        }
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = text("无法创建诊断报告：") + file.errorString();
        }
        return false;
    }
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    stream.setGenerateByteOrderMark(true);
    stream << reportText();
    stream.flush();
    if (stream.status() != QTextStream::Ok || !file.commit()) {
        if (error) {
            *error = text("无法原子保存诊断报告：") + file.errorString();
        }
        return false;
    }
    return true;
}

} // namespace diagnostics
