// xlsxzipreader.cpp

#include "xlsxzipreader_p.h"

#include <private/qzipreader_p.h>

QT_BEGIN_NAMESPACE_XLSX

ZipReader::ZipReader(const QString &filePath)
    : m_reader(new QZipReader(filePath))
{
    init();
}

ZipReader::ZipReader(QIODevice *device)
    : m_reader(new QZipReader(device))
{
    init();
}

ZipReader::~ZipReader()
{
}

void ZipReader::init()
{
    const auto &allFiles = m_reader->fileInfoList();
    quint64 totalUncompressed = 0;
    if (static_cast<quint64>(allFiles.size()) > QXLSX_MAX_PACKAGE_ENTRIES) {
        return;
    }
    for (const auto &fi : allFiles) {
        if (fi.size < 0
            || static_cast<quint64>(fi.size) > QXLSX_MAX_XML_PART_BYTES
            || totalUncompressed > QXLSX_MAX_PACKAGE_UNCOMPRESSED_BYTES
            || static_cast<quint64>(fi.size)
                > QXLSX_MAX_PACKAGE_UNCOMPRESSED_BYTES - totalUncompressed) {
            m_filePaths.clear();
            m_fileSizes.clear();
            return;
        }
        totalUncompressed += static_cast<quint64>(fi.size);
        m_fileSizes.insert(fi.filePath, fi.size);
        if (fi.isFile || (!fi.isDir && !fi.isFile && !fi.isSymLink))
            m_filePaths.append(fi.filePath);
    }
    m_safe = true;
}

bool ZipReader::exists() const
{
    return m_reader->exists() && m_safe;
}

bool ZipReader::isSafe() const
{
    return m_safe;
}

QStringList ZipReader::filePaths() const
{
    return m_filePaths;
}

QByteArray ZipReader::fileData(const QString &fileName) const
{
    const auto size = m_fileSizes.constFind(fileName);
    if (size == m_fileSizes.constEnd()
        || *size < 0
        || static_cast<quint64>(*size) > QXLSX_MAX_XML_PART_BYTES) {
        return QByteArray();
    }
    return m_reader->fileData(fileName);
}

QT_END_NAMESPACE_XLSX
