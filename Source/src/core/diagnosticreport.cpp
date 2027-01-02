#include "diagnosticreport.h"

#include "appversion.h"
#include "atomicdocumentwriter.h"
#include "crashdump.h"
#include "i18n.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QLocale>
#include <QScreen>
#include <QSysInfo>
#include <QThread>

namespace {


QString screenText()
{
    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen) {
        return i18n::tr("不可用");
    }
    return i18n::tr("%1x%2，逻辑 DPI %3")
        .arg(screen->size().width())
        .arg(screen->size().height())
        .arg(screen->logicalDotsPerInch(), 0, 'f', 1);
}

} // namespace

namespace diagnostics {

QString reportText()
{
    return i18n::tr("Compare 诊断报告\n"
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
                "崩溃诊断目录：%18\n"
                "\n"
                "隐私边界：本报告不包含输入文件路径、文件内容、差异内容或报告内容；软件不会自动上传本报告。\n"
                "运行事件日志：当前版本不在后台自动采集或写入持久化事件日志。\n"
                "\n"
                "问题反馈建议补充（选填）：\n"
                "发生问题的操作步骤：\n"
                "预期结果与实际现象：\n")
        .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs))
        .arg(QString::fromLatin1(BINARY_FILE_COMPARER_VERSION))
        .arg(BINARY_FILE_COMPARER_VERSION_MAJOR)
        .arg(QStringLiteral("%1.%2").arg(BINARY_FILE_COMPARER_VERSION_MINOR).arg(BINARY_FILE_COMPARER_VERSION_PATCH))
        .arg(QString::fromLatin1(BINARY_FILE_COMPARER_BUILD))
        .arg(QString::fromLatin1(BINARY_FILE_COMPARER_COMPILED_AT))
        .arg(i18n::isEnglish() ? QStringLiteral("Li Hao") : QString::fromUtf8(BINARY_FILE_COMPARER_AUTHOR))
        .arg(QString::fromLatin1(qVersion()))
        .arg(QSysInfo::prettyProductName())
        .arg(QSysInfo::kernelType())
        .arg(QSysInfo::kernelVersion())
        .arg(QSysInfo::currentCpuArchitecture())
        .arg(QSysInfo::buildCpuArchitecture())
        .arg(sizeof(void*) * 8)
        .arg(QLocale::system().name())
        .arg(QThread::idealThreadCount())
        .arg(screenText())
        .arg(QDir::toNativeSeparators(crashdump::dumpDirectory()));
}

bool saveReport(const QString& path, QString* error)
{
    if (path.trimmed().isEmpty()) {
        if (error) {
            *error = i18n::tr("诊断报告路径不能为空。");
        }
        return false;
    }
    return atomicwriter::writeTextWithEncoding(
        path, reportText(), textcodec::Encoding::Utf8Bom, true, QByteArrayLiteral("\r\n"), error);
}

} // namespace diagnostics
