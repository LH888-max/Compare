#include "texteditfile.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <iostream>

namespace {

bool require(bool condition, const char* message)
{
    if (!condition) std::cerr << "FAILED: " << message << std::endl;
    return condition;
}

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Truncate)
        && file.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!require(directory.isValid(), "temporary directory should be valid")) return 1;
    const QString path = directory.filePath(QString::fromUtf8("文本 编辑.txt"));
    int failures = 0;

    const QByteArray bom("\xEF\xBB\xBF", 3);
    failures += !require(writeFile(path, bom + QByteArray("第一行\r\n第二行\r\n")),
                         "BOM CRLF fixture should be written");
    textedit::TextDocumentSnapshot snapshot;
    QString error;
    failures += !require(textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && snapshot.utf8Bom
                         && snapshot.lineEnding == QByteArray("\r\n")
                         && snapshot.text == QString::fromUtf8("第一行\r\n第二行\r\n"),
                         "loader should preserve UTF-8 BOM and CRLF metadata");
    failures += !require(textedit::saveTextDocument(
                             &snapshot, QString::fromUtf8("第一行\n已修改\n"), &error)
                         && readFile(path) == bom + QByteArray("第一行\r\n已修改\r\n"),
                         "atomic save should restore the original BOM and line ending style");

    failures += !require(writeFile(path, QByteArray("external\n")),
                         "external replacement should be written");
    failures += !require(!textedit::saveTextDocument(
                             &snapshot, QStringLiteral("must not overwrite"), &error)
                         && error.contains(QString::fromUtf8("外部发生变化"))
                         && readFile(path) == QByteArray("external\n"),
                         "external changes should be rejected without overwriting them");

    failures += !require(!textedit::loadTextDocument(path, 1, &snapshot, &error)
                         && error.contains(QString::fromUtf8("内存上限")),
                         "editing byte limit should be enforced before reading");

    failures += !require(writeFile(path, QByteArray("bounded\n"))
                         && textedit::loadTextDocument(path, 1024, &snapshot, &error),
                         "bounded external-growth fixture should load");
    QFile grown(path);
    failures += !require(grown.open(QIODevice::ReadWrite)
                         && grown.resize(2 * 1024 * 1024),
                         "external file should grow beyond the editing limit");
    grown.close();
    failures += !require(!textedit::saveTextDocument(
                             &snapshot, QStringLiteral("must not read or overwrite"), &error)
                         && error.contains(QString::fromUtf8("外部发生变化"))
                         && QFileInfo(path).size() == 2 * 1024 * 1024,
                         "external size growth should be rejected before readAll");

    failures += !require(writeFile(path, QByteArray("\xff\xfe", 2))
                         && !textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && error.contains(QStringLiteral("UTF-8")),
                         "invalid UTF-8 should be rejected explicitly");

    const QByteArray truncatedUtf8("\x41\xE4\xB8", 3);
    failures += !require(writeFile(path, truncatedUtf8)
                         && !textedit::loadTextDocument(path, 1024, &snapshot, &error)
                         && error.contains(QStringLiteral("UTF-8"))
                         && readFile(path) == truncatedUtf8,
                         "truncated trailing UTF-8 sequence should be rejected without losing bytes");

    if (failures == 0) std::cout << "All text edit file tests passed" << std::endl;
    return failures == 0 ? 0 : 1;
}
