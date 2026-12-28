// xlsxzipreader_p.h

#ifndef QXLSX_XLSXZIPREADER_P_H
#define QXLSX_XLSXZIPREADER_P_H

#include "xlsxglobal.h"

#include <QFile>
#include <QHash>
#include <QIODevice>
#include <QStringList>

#include <memory>

QT_BEGIN_NAMESPACE_XLSX

class ZipReader
{
public:
    explicit ZipReader(const QString &fileName);
    explicit ZipReader(QIODevice *device);
    ~ZipReader();

    bool exists() const;
    bool isSafe() const;
    bool overflowed() const;
    void setMaxPartBytes(quint64 maxBytes);
    void setMaxTotalBytes(quint64 maxBytes);
    QStringList filePaths() const;
    QByteArray fileData(const QString &fileName,
                        quint64 maxBytes = QXLSX_MAX_XML_PART_BYTES) const;

private:
    struct ZipEntry {
        quint64 localHeaderOffset = 0;
        quint64 compressedSize = 0;
        quint64 declaredUncompressedSize = 0;
        quint16 method = 0;
        quint16 flags = 0;
    };

    Q_DISABLE_COPY(ZipReader)
    void init();

    std::unique_ptr<QFile> m_ownedFile;
    QIODevice *m_device = nullptr;
    QStringList m_filePaths;
    QHash<QString, ZipEntry> m_entries;
    quint64 m_maxPartBytes = QXLSX_MAX_XML_PART_BYTES;
    quint64 m_maxTotalBytes = QXLSX_MAX_PACKAGE_UNCOMPRESSED_BYTES;
    mutable quint64 m_totalExtractedBytes = 0;
    bool m_exists = false;
    mutable bool m_safe = false;
    mutable bool m_overflowed = false;
};

QT_END_NAMESPACE_XLSX

#endif // QXLSX_XLSXZIPREADER_P_H
