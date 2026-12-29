#include "executablecomparer.h"
#include "executablecomparer_internal.h"
#include "peauthenticode.h"
#include "i18n.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QTimeZone>
#include <QVector>

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <winver.h>
#endif

using executablecompare::FieldGroup;
using executablecompare::detail::PeSectionRange;
using executablecompare::detail::hexValue;
using executablecompare::detail::hexValue64;
using executablecompare::detail::insertField;
using executablecompare::detail::little16;
using executablecompare::detail::little32;
using executablecompare::detail::little64;

namespace {

QString dataDirectoryName(quint32 index)
{
    static const char* kNames[] = {
        i18n::trNoop("导出表"), i18n::trNoop("导入表"), i18n::trNoop("资源表"), i18n::trNoop("异常表"),
        i18n::trNoop("证书表"), i18n::trNoop("重定位表"), i18n::trNoop("调试信息"), i18n::trNoop("架构"),
        i18n::trNoop("全局指针"), i18n::trNoop("TLS 表"), i18n::trNoop("加载配置"), i18n::trNoop("绑定导入"),
        "IAT", i18n::trNoop("延迟导入"), i18n::trNoop("CLR 运行时"), i18n::trNoop("保留")
    };
    if (index < sizeof(kNames) / sizeof(kNames[0])) {
        return i18n::tr(kNames[index]);
    }
    return i18n::tr("目录 #%1").arg(index + 1);
}

QString machineName(quint16 machine)
{
    switch (machine) {
    case 0x014c:
        return i18n::tr("x86 (0x014C)");
    case 0x8664:
        return i18n::tr("x64 (0x8664)");
    case 0x01c0:
        return i18n::tr("ARM (0x01C0)");
    case 0xaa64:
        return i18n::tr("ARM64 (0xAA64)");
    default:
        return i18n::tr("未知 (") + hexValue(machine, 4) + QLatin1Char(')');
    }
}

QString subsystemName(quint16 subsystem)
{
    switch (subsystem) {
    case 1:
        return i18n::tr("Native (1)");
    case 2:
        return i18n::tr("Windows GUI (2)");
    case 3:
        return i18n::tr("Windows Console (3)");
    case 9:
        return i18n::tr("Windows CE GUI (9)");
    case 10:
        return i18n::tr("EFI Application (10)");
    default:
        return i18n::tr("未知 (") + QString::number(subsystem) + QLatin1Char(')');
    }
}

bool readPeMetadata(const QString& path,
                    executablecompare::ExecutableMetadata* metadata,
                    QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = i18n::tr("无法读取可执行文件：") + file.errorString();
        return false;
    }
    const qint64 fileSize = file.size();
    const QByteArray dosHeader = file.read(64);
    if (dosHeader.size() != 64 || dosHeader.at(0) != 'M' || dosHeader.at(1) != 'Z') {
        *error = i18n::tr("文件不是有效的 Windows PE 可执行文件：") + path;
        return false;
    }
    const quint32 peOffset = little32(dosHeader, 60);
    if (peOffset > static_cast<quint64>(fileSize)
        || static_cast<quint64>(fileSize) - peOffset < 24
        || !file.seek(peOffset)) {
        *error = i18n::tr("PE 头偏移无效：") + path;
        return false;
    }
    const QByteArray peHeader = file.read(24);
    if (peHeader.size() != 24 || peHeader.left(4) != QByteArray("PE\0\0", 4)) {
        *error = i18n::tr("文件缺少有效的 PE 签名：") + path;
        return false;
    }
    const quint16 machine = little16(peHeader, 4);
    const quint16 sectionCount = little16(peHeader, 6);
    const quint32 timestamp = little32(peHeader, 8);
    const quint16 optionalSize = little16(peHeader, 20);
    const quint16 characteristics = little16(peHeader, 22);
    if (optionalSize < 70 || optionalSize > 4096) {
        *error = i18n::tr("PE 可选头大小无效：") + path;
        return false;
    }
    const QByteArray optionalHeader = file.read(optionalSize);
    if (optionalHeader.size() != optionalSize) {
        *error = i18n::tr("PE 可选头读取不完整：") + path;
        return false;
    }
    const quint16 magic = little16(optionalHeader, 0);
    if (magic != 0x010b && magic != 0x020b) {
        *error = i18n::tr("不支持的 PE 可选头格式：") + path;
        return false;
    }
    const quint16 subsystem = little16(optionalHeader, 68);

    insertField(metadata, FieldGroup::Basic, i18n::tr("文件大小（字节）"), QString::number(fileSize));
    insertField(metadata, FieldGroup::PeHeader, i18n::tr("PE 架构"), machineName(machine));
    insertField(metadata, FieldGroup::PeHeader, i18n::tr("节数量"), QString::number(sectionCount));
    insertField(
        metadata, FieldGroup::PeHeader, i18n::tr("PE 链接时间（UTC）"),
        QDateTime::fromSecsSinceEpoch(timestamp, QTimeZone::UTC).toString(Qt::ISODate));
    const auto decodePeChars = [](quint16 ch) -> QString {
        QStringList flags;
        if (ch & 0x0002) flags << i18n::tr("可执行");
        if (ch & 0x0020) flags << i18n::tr("大地址感知");
        if (ch & 0x0100) flags << i18n::tr("32位");
        if (ch & 0x0200) flags << i18n::tr("已剥离调试");
        if (ch & 0x1000) flags << i18n::tr("系统文件");
        if (ch & 0x2000) flags << i18n::tr("DLL");
        return flags.isEmpty() ? hexValue(ch, 4) : (hexValue(ch, 4) + i18n::tr(" (") + flags.join(QLatin1Char('|')) + QLatin1Char(')'));
    };
    const auto decodeDllChars = [](quint16 dc) -> QString {
        QStringList flags;
        if (dc & 0x0020) flags << i18n::tr("高熵ASLR");
        if (dc & 0x0040) flags << i18n::tr("动态基址");
        if (dc & 0x0080) flags << i18n::tr("强制签名");
        if (dc & 0x0100) flags << i18n::tr("NX兼容");
        if (dc & 0x0400) flags << i18n::tr("无SEH");
        if (dc & 0x4000) flags << i18n::tr("CFG保护");
        if (dc & 0x8000) flags << i18n::tr("终端服务感知");
        return flags.isEmpty() ? hexValue(dc, 4) : (hexValue(dc, 4) + i18n::tr(" (") + flags.join(QLatin1Char('|')) + QLatin1Char(')'));
    };
    insertField(metadata, FieldGroup::PeHeader, i18n::tr("PE 特征"), decodePeChars(characteristics));
    insertField(metadata, FieldGroup::PeHeader, i18n::tr("PE 格式"),
                magic == 0x020b ? i18n::tr("PE32+ (64位, 0x020B)")
                                : i18n::tr("PE32 (32位, 0x010B)"));
    insertField(metadata, FieldGroup::PeHeader, i18n::tr("PE 子系统"), subsystemName(subsystem));
    if (optionalSize >= 72) {
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("PE DLL 特征"), decodeDllChars(little16(optionalHeader, 70)));
    }
    if (optionalSize >= 68) {
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("入口点"), hexValue(little32(optionalHeader, 16), 8));
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("镜像大小（字节）"),
                    QString::number(little32(optionalHeader, 56)));
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("头部大小（字节）"),
                    QString::number(little32(optionalHeader, 60)));
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("校验和"), hexValue(little32(optionalHeader, 64), 8));
    }
    if (optionalSize >= 40) {
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("节对齐"),
                    QString::number(little32(optionalHeader, 32)));
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("文件对齐"),
                    QString::number(little32(optionalHeader, 36)));
    }
    if (magic == 0x020b && optionalSize >= 32) {
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("镜像基址"), hexValue64(little64(optionalHeader, 24), 16));
    } else if (magic == 0x010b && optionalSize >= 32) {
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("镜像基址"), hexValue(little32(optionalHeader, 28), 8));
    }
    quint32 exportRva = 0;
    quint32 exportSize = 0;
    quint32 importRva = 0;
    quint32 importSize = 0;
    quint32 securityOffset = 0;
    quint32 securitySize = 0;
    const int dataDirectoryCountOffset = magic == 0x020b ? 108 : 92;
    if (optionalSize >= dataDirectoryCountOffset + 4) {
        const quint32 dataDirectoryCount = little32(optionalHeader, dataDirectoryCountOffset);
        const quint64 directoryBytesOffset = static_cast<quint64>(dataDirectoryCountOffset) + 4;
        const quint64 directoryBytesAvailable = optionalSize >= directoryBytesOffset
            ? (static_cast<quint64>(optionalSize) - directoryBytesOffset) : 0;
        if (dataDirectoryCount > directoryBytesAvailable / 8) {
            *error = i18n::tr("PE 数据目录数量超出可选头范围：") + path;
            return false;
        }
        insertField(metadata, FieldGroup::PeHeader, i18n::tr("数据目录数量"),
                    QString::number(dataDirectoryCount));
        for (quint32 index = 0; index < dataDirectoryCount; ++index) {
            const int entryOffset = dataDirectoryCountOffset + 4 + static_cast<int>(index * 8);
            const quint32 dirRva = little32(optionalHeader, entryOffset);
            const quint32 dirSize = little32(optionalHeader, entryOffset + 4);
            if (index == 0) {
                exportRva = dirRva;
                exportSize = dirSize;
            } else if (index == 1) {
                importRva = dirRva;
                importSize = dirSize;
            } else if (index == 4) {
                securityOffset = dirRva;
                securitySize = dirSize;
            }
            if (dirRva != 0 || dirSize != 0) {
                const QString dirLabel = dataDirectoryName(index);
                insertField(metadata, FieldGroup::PeHeader,
                            i18n::tr("数据目录 [%1] RVA").arg(dirLabel),
                            hexValue(dirRva, 8));
                insertField(metadata, FieldGroup::PeHeader,
                            i18n::tr("数据目录 [%1] 大小").arg(dirLabel),
                            QString::number(dirSize));
            }
        }
    }

    QVector<PeSectionRange> sections;
    sections.reserve(sectionCount);
    QHash<QString, int> sectionNameCounts;

    const quint64 sectionTableOffset = static_cast<quint64>(peOffset) + 24u + optionalSize;
    const quint64 sectionTableBytes = static_cast<quint64>(sectionCount) * 40u;
    if (sectionTableOffset > static_cast<quint64>(fileSize)
        || sectionTableBytes > static_cast<quint64>(fileSize) - sectionTableOffset) {
        *error = i18n::tr("PE 节表范围无效或文件被截断：") + path;
        return false;
    }
    for (quint16 index = 0; index < sectionCount; ++index) {
        const quint64 sectionOffset = sectionTableOffset + static_cast<quint64>(index) * 40u;
        if (!file.seek(static_cast<qint64>(sectionOffset))) {
            *error = i18n::tr("无法定位 PE 节表：") + path;
            return false;
        }
        const QByteArray section = file.read(40);
        if (section.size() != 40) {
            *error = i18n::tr("PE 节表读取不完整：") + path;
            return false;
        }
        QByteArray nameBytes = section.left(8);
        const int terminator = nameBytes.indexOf('\0');
        if (terminator >= 0) {
            nameBytes.truncate(terminator);
        }
        QString secName = QString::fromLatin1(nameBytes).trimmed();
        if (secName.isEmpty()) {
            secName = QStringLiteral("#%1").arg(index + 1);
        }
        const int seen = ++sectionNameCounts[secName];
        const QString uniqueSecName = seen > 1 ? QStringLiteral("%1#%2").arg(secName).arg(seen) : secName;

        PeSectionRange secRange;
        secRange.name = uniqueSecName;
        secRange.virtualSize = little32(section, 8);
        secRange.virtualAddress = little32(section, 12);
        secRange.rawSize = little32(section, 16);
        secRange.rawOffset = little32(section, 20);
        sections.append(secRange);
        const QString sectionPrefix = i18n::tr("节 [%1] ").arg(uniqueSecName);
        insertField(metadata, FieldGroup::Sections, sectionPrefix + i18n::tr("虚拟大小"),
                    QString::number(secRange.virtualSize));
        insertField(metadata, FieldGroup::Sections, sectionPrefix + i18n::tr("RVA"), hexValue(secRange.virtualAddress, 8));
        insertField(metadata, FieldGroup::Sections, sectionPrefix + i18n::tr("原始大小"),
                    QString::number(secRange.rawSize));
        insertField(metadata, FieldGroup::Sections, sectionPrefix + i18n::tr("原始偏移"),
                    hexValue(secRange.rawOffset, 8));
        const quint32 secChars = little32(section, 36);
        QStringList secFlags;
        if (secChars & 0x00000020u) secFlags << i18n::tr("代码");
        if (secChars & 0x00000040u) secFlags << i18n::tr("已初始化数据");
        if (secChars & 0x00000080u) secFlags << i18n::tr("未初始化数据");
        if (secChars & 0x02000000u) secFlags << i18n::tr("可丢弃");
        if (secChars & 0x10000000u) secFlags << i18n::tr("共享");
        if (secChars & 0x20000000u) secFlags << i18n::tr("可执行");
        if (secChars & 0x40000000u) secFlags << i18n::tr("可读");
        if (secChars & 0x80000000u) secFlags << i18n::tr("可写");
        const QString secCharText = secFlags.isEmpty()
            ? hexValue(secChars, 8)
            : (hexValue(secChars, 8) + i18n::tr(" (") + secFlags.join(QLatin1Char('|')) + QLatin1Char(')'));
        insertField(metadata, FieldGroup::Sections, sectionPrefix + i18n::tr("特征"), secCharText);
    }

    const quint64 uFileSize = static_cast<quint64>(fileSize);
    executablecompare::detail::parseExportTable(file, uFileSize, sections,
                                                exportRva, exportSize, metadata);
    executablecompare::detail::parseImportTable(file, uFileSize, sections,
                                                importRva, importSize, magic == 0x020b, metadata);

    // Security Directory (Data Directory 4 — VirtualAddress is a raw file offset)
    if (securityOffset != 0 && securitySize >= 8
        && static_cast<quint64>(securityOffset) + static_cast<quint64>(securitySize) <= uFileSize) {
        insertField(metadata, FieldGroup::Signature, i18n::tr("数字签名"),
                    i18n::tr("已签名（Authenticode PKCS#7，%1 字节）").arg(securitySize));
        const executablecompare::AuthenticodeInfo sig =
            executablecompare::inspectAuthenticodeSignature(path);
        if (sig.parsed) {
            if (!sig.subjectName.isEmpty())
                insertField(metadata, FieldGroup::Signature, i18n::tr("签名者主题"), sig.subjectName);
            if (!sig.subjectFullDn.isEmpty())
                insertField(metadata, FieldGroup::Signature, i18n::tr("签名者完整主题"), sig.subjectFullDn);
            if (!sig.issuerName.isEmpty())
                insertField(metadata, FieldGroup::Signature, i18n::tr("颁发者"), sig.issuerName);
            if (!sig.serialNumberHex.isEmpty())
                insertField(metadata, FieldGroup::Signature, i18n::tr("证书序列号"), sig.serialNumberHex);
            if (!sig.thumbprintSha1.isEmpty())
                insertField(metadata, FieldGroup::Signature, i18n::tr("证书指纹 SHA-1"), sig.thumbprintSha1);
            if (!sig.notBeforeUtc.isEmpty())
                insertField(metadata, FieldGroup::Signature, i18n::tr("有效期起（UTC）"), sig.notBeforeUtc);
            if (!sig.notAfterUtc.isEmpty())
                insertField(metadata, FieldGroup::Signature, i18n::tr("有效期止（UTC）"), sig.notAfterUtc);
            if (!sig.digestAlgorithm.isEmpty())
                insertField(metadata, FieldGroup::Signature, i18n::tr("摘要算法"), sig.digestAlgorithm);
        } else if (!sig.diagnostic.isEmpty()) {
            insertField(metadata, FieldGroup::Signature, i18n::tr("证书解析"), sig.diagnostic);
        }
    } else {
        insertField(metadata, FieldGroup::Signature, i18n::tr("数字签名"), i18n::tr("未签名"));
    }
    return true;
}

#ifdef Q_OS_WIN

struct Translation {
    WORD language;
    WORD codePage;
};

QString versionNumber(DWORD mostSignificant, DWORD leastSignificant)
{
    return i18n::tr("%1.%2.%3.%4")
        .arg(HIWORD(mostSignificant))
        .arg(LOWORD(mostSignificant))
        .arg(HIWORD(leastSignificant))
        .arg(LOWORD(leastSignificant));
}

QString versionString(const QByteArray& buffer,
                      const QVector<Translation>& translations,
                      const QString& key)
{
    for (int i = 0; i < translations.size(); ++i) {
        const QString query = i18n::tr("\\StringFileInfo\\%1%2\\%3")
            .arg(translations.at(i).language, 4, 16, QLatin1Char('0'))
            .arg(translations.at(i).codePage, 4, 16, QLatin1Char('0'))
            .arg(key);
        const std::wstring wideQuery = query.toStdWString();
        LPVOID value = 0;
        UINT length = 0;
        if (VerQueryValueW(const_cast<char*>(buffer.constData()),
                           wideQuery.c_str(),
                           &value,
                           &length)
            && value && length > 0) {
            QString result = QString::fromWCharArray(static_cast<const wchar_t*>(value),
                                                     static_cast<int>(length));
            while (!result.isEmpty() && result.endsWith(QChar(0))) {
                result.chop(1);
            }
            return result;
        }
    }
    return QString();
}

bool readVersionResource(const QString& path,
                         executablecompare::ExecutableMetadata* metadata,
                         QString* error)
{
    const std::wstring widePath = path.toStdWString();
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(widePath.c_str(), &ignored);
    if (size == 0) {
        insertField(metadata, FieldGroup::Basic, i18n::tr("版本资源"), i18n::tr("无"));
        return true;
    }
    const DWORD maximumVersionBytes = 64u * 1024u * 1024u;
    if (size > maximumVersionBytes) {
        *error = i18n::tr("可执行文件版本资源超过 64 MiB 安全上限：") + path;
        return false;
    }
    QByteArray buffer(static_cast<int>(size), 0);
    if (!GetFileVersionInfoW(widePath.c_str(), 0, size, buffer.data())) {
        *error = i18n::tr("无法读取可执行文件版本资源：") + path;
        return false;
    }

    insertField(metadata, FieldGroup::Basic, i18n::tr("版本资源"), i18n::tr("有"));
    LPVOID fixedValue = 0;
    UINT fixedLength = 0;
    if (VerQueryValueW(buffer.data(), L"\\", &fixedValue, &fixedLength)
        && fixedValue && fixedLength >= sizeof(VS_FIXEDFILEINFO)) {
        const VS_FIXEDFILEINFO* fixed = static_cast<const VS_FIXEDFILEINFO*>(fixedValue);
        if (fixed->dwSignature == 0xFEEF04BD) {
            insertField(
                metadata, FieldGroup::Basic, i18n::tr("文件版本（固定）"),
                versionNumber(fixed->dwFileVersionMS, fixed->dwFileVersionLS));
            insertField(
                metadata, FieldGroup::Basic, i18n::tr("产品版本（固定）"),
                versionNumber(fixed->dwProductVersionMS, fixed->dwProductVersionLS));
            insertField(metadata, FieldGroup::Basic, i18n::tr("版本标志"), hexValue(fixed->dwFileFlags, 8));
            insertField(metadata, FieldGroup::Basic, i18n::tr("目标操作系统"), hexValue(fixed->dwFileOS, 8));
            insertField(metadata, FieldGroup::Basic, i18n::tr("文件类型"), hexValue(fixed->dwFileType, 8));
        }
    }

    QVector<Translation> translations;
    LPVOID translationValue = 0;
    UINT translationLength = 0;
    if (VerQueryValueW(buffer.data(), L"\\VarFileInfo\\Translation",
                       &translationValue, &translationLength)
        && translationValue && translationLength >= sizeof(Translation)) {
        const Translation* values = static_cast<const Translation*>(translationValue);
        const int count = static_cast<int>(translationLength / sizeof(Translation));
        for (int i = 0; i < count; ++i) {
            translations.append(values[i]);
        }
    }
    if (translations.isEmpty()) {
        Translation fallback;
        fallback.language = 0x0409;
        fallback.codePage = 0x04b0;
        translations.append(fallback);
    }
    QStringList translationNames;
    for (int i = 0; i < translations.size(); ++i) {
        translationNames.append(i18n::tr("%1-%2")
                                    .arg(translations.at(i).language, 4, 16, QLatin1Char('0'))
                                    .arg(translations.at(i).codePage, 4, 16, QLatin1Char('0'))
                                    .toUpper());
    }
    insertField(metadata, FieldGroup::Basic, i18n::tr("版本资源语言-代码页"), translationNames.join(i18n::tr(", ")));

    const QMap<QString, QString> stringFields = {
        {QStringLiteral("Comments"), i18n::tr("备注")},
        {QStringLiteral("CompanyName"), i18n::tr("公司名称")},
        {QStringLiteral("FileDescription"), i18n::tr("文件说明")},
        {QStringLiteral("FileVersion"), i18n::tr("文件版本（文本）")},
        {QStringLiteral("InternalName"), i18n::tr("内部名称")},
        {QStringLiteral("LegalCopyright"), i18n::tr("版权")},
        {QStringLiteral("OriginalFilename"), i18n::tr("原始文件名")},
        {QStringLiteral("PrivateBuild"), i18n::tr("私有构建")},
        {QStringLiteral("ProductName"), i18n::tr("产品名称")},
        {QStringLiteral("ProductVersion"), i18n::tr("产品版本（文本）")},
        {QStringLiteral("SpecialBuild"), i18n::tr("特殊构建")}
    };
    for (QMap<QString, QString>::const_iterator it = stringFields.constBegin();
         it != stringFields.constEnd(); ++it) {
        const QString value = versionString(buffer, translations, it.key());
        if (!value.isEmpty()) {
            insertField(metadata, FieldGroup::Basic, it.value(), value);
        }
    }
    return true;
}

#endif

bool readExecutableMetadata(const QString& path,
                            executablecompare::ExecutableMetadata* metadata,
                            QString* error)
{
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        *error = i18n::tr("可执行文件不存在：") + path;
        return false;
    }
    metadata->path = info.absoluteFilePath();
    if (!readPeMetadata(path, metadata, error)) {
        return false;
    }
#ifdef Q_OS_WIN
    return readVersionResource(path, metadata, error);
#else
    *error = i18n::tr("可执行文件版本资源比较当前仅支持 Windows。\n");
    return false;
#endif
}

} // namespace

namespace executablecompare {

ExecutableProgress::ExecutableProgress()
    : filesProcessed(0), filesTotal(2)
{
}

ExecutableCompareResult::ExecutableCompareResult()
    : ok(false), canceled(false), equal(false)
{
}

ExecutableCompareResult compareExecutables(const QString& leftPath,
                                            const QString& rightPath,
                                            CancelCallback shouldCancel,
                                            ProgressCallback onProgress)
{
    ExecutableCompareResult result;
    ExecutableProgress progress;
    if (onProgress) {
        onProgress(progress);
    }
    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        return result;
    }
    if (!readExecutableMetadata(leftPath, &result.left, &result.error)) {
        return result;
    }
    progress.filesProcessed = 1;
    if (onProgress) {
        onProgress(progress);
    }
    if (shouldCancel && shouldCancel()) {
        result.canceled = true;
        return result;
    }
    if (!readExecutableMetadata(rightPath, &result.right, &result.error)) {
        return result;
    }
    progress.filesProcessed = 2;
    if (onProgress) {
        onProgress(progress);
    }

    QSet<QString> fields;
    for (QMap<QString, QString>::const_iterator it = result.left.fields.constBegin();
         it != result.left.fields.constEnd(); ++it) {
        fields.insert(it.key());
    }
    for (QMap<QString, QString>::const_iterator it = result.right.fields.constBegin();
         it != result.right.fields.constEnd(); ++it) {
        fields.insert(it.key());
    }
    QStringList orderedFields = fields.values();
    orderedFields.sort(Qt::CaseInsensitive);
    for (int i = 0; i < orderedFields.size(); ++i) {
        const QString field = orderedFields.at(i);
        const bool hasLeft = result.left.fields.contains(field);
        const bool hasRight = result.right.fields.contains(field);
        const QString leftValue = result.left.fields.value(field);
        const QString rightValue = result.right.fields.value(field);
        if (hasLeft != hasRight || leftValue != rightValue) {
            ExecutableDifference difference;
            difference.field = field;
            difference.leftValue = leftValue;
            difference.rightValue = rightValue;
            result.differences.append(difference);
        }
    }
    detail::diffExportTables(result.left, result.right, &result.exportDifferences);
    detail::diffImportTables(result.left, result.right, &result.importDifferences);
    result.equal = result.differences.isEmpty()
        && result.exportDifferences.isEmpty()
        && result.importDifferences.isEmpty();
    result.ok = true;
    return result;
}

bool readPeFileVersionFast(const QString& path, QString* versionOut)
{
    if (versionOut) versionOut->clear();
    if (path.isEmpty() || !versionOut) return false;
    QFile probe(path);
    char mz[2] = {};
    if (!probe.open(QIODevice::ReadOnly) || probe.size() < 64
        || probe.read(mz, 2) != 2 || mz[0] != 'M' || mz[1] != 'Z') {
        return false;
    }
    probe.close();
#ifdef Q_OS_WIN
    QString np = path; np.replace(QLatin1Char('/'), QLatin1Char('\\'));
    if (np.size() >= 240 && !np.startsWith(QLatin1String("\\\\?\\")))
        np = np.startsWith(QLatin1String("\\\\")) ? (QStringLiteral("\\\\?\\UNC\\") + np.mid(2)) : (QStringLiteral("\\\\?\\") + np);
    const std::wstring widePath = np.toStdWString();
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeExW(FILE_VER_GET_NEUTRAL, widePath.c_str(), &ignored);
    if (size == 0 || size > 64u * 1024u * 1024u) return false;
    QByteArray buffer(static_cast<int>(size), 0);
    if (!GetFileVersionInfoExW(FILE_VER_GET_NEUTRAL, widePath.c_str(), 0, size, buffer.data())) return false;
    bool hasFixedZero = false;
    LPVOID fixedValue = nullptr;
    UINT fixedLength = 0;
    if (VerQueryValueW(buffer.data(), L"\\", &fixedValue, &fixedLength)
        && fixedValue && fixedLength >= sizeof(VS_FIXEDFILEINFO)) {
        const auto* fixed = static_cast<const VS_FIXEDFILEINFO*>(fixedValue);
        if (fixed->dwSignature == 0xFEEF04BDu) {
            if (fixed->dwFileVersionMS != 0 || fixed->dwFileVersionLS != 0) {
                *versionOut = versionNumber(fixed->dwFileVersionMS, fixed->dwFileVersionLS);
                return true;
            }
            hasFixedZero = true;
        }
    }
    QVector<Translation> translations;
    LPVOID transValue = nullptr;
    UINT transLength = 0;
    if (VerQueryValueW(buffer.data(), L"\\VarFileInfo\\Translation", &transValue, &transLength)
        && transValue && transLength >= sizeof(Translation)) {
        const auto* values = static_cast<const Translation*>(transValue);
        const int count = static_cast<int>(transLength / sizeof(Translation));
        for (int i = 0; i < count; ++i) translations.append(values[i]);
    }
    if (translations.isEmpty()) translations.append(Translation{0x0409, 0x04b0});
    const QString strVer = versionString(buffer, translations, QStringLiteral("FileVersion")).trimmed();
    if (!strVer.isEmpty()) {
        *versionOut = strVer;
        return true;
    }
    if (hasFixedZero) {
        *versionOut = QStringLiteral("0.0.0.0");
        return true;
    }
#endif
    return false;
}

} // namespace executablecompare
