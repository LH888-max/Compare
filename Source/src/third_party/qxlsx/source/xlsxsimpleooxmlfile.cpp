// xlsxsimpleooxmlfile.cpp

#include "xlsxsimpleooxmlfile_p.h"

#include <QIODevice>

QT_BEGIN_NAMESPACE_XLSX

SimpleOOXmlFile::SimpleOOXmlFile(CreateFlag flag)
    : AbstractOOXmlFile(flag)
{
}

void SimpleOOXmlFile::saveToXmlFile(QIODevice *device) const
{
    device->write(xmlData);
}

QByteArray SimpleOOXmlFile::saveToXmlData() const
{
    return xmlData;
}

bool SimpleOOXmlFile::loadFromXmlData(const QByteArray &data)
{
    if (static_cast<quint64>(data.size()) > QXLSX_MAX_XML_PART_BYTES) {
        xmlData.clear();
        return false;
    }
    xmlData = data;
    return true;
}

bool SimpleOOXmlFile::loadFromXmlFile(QIODevice *device)
{
    xmlData = device->read(static_cast<qint64>(QXLSX_MAX_XML_PART_BYTES + 1));
    if (xmlData.size() > QXLSX_MAX_XML_PART_BYTES) {
        xmlData.clear();
        return false;
    }
    return true;
}

QT_END_NAMESPACE_XLSX
