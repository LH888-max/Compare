#ifndef HTMLTABLEPARSER_H
#define HTMLTABLEPARSER_H

#include <QString>
#include <QStringList>

namespace htmltable {

constexpr qint64 kMaximumHtmlBytes = 64ll * 1024ll * 1024ll;
constexpr quint64 kMaxCells = 1000000ull;

struct ParseOptions {
    int tableIndex = 0;
    bool expandMerged = false;
};

bool isHtmlPath(const QString& path);
QStringList tableNames(const QString& htmlPath, QString* error);
bool convertToTabSeparated(const QString& htmlPath,
                           const QString& outputPath,
                           bool hasHeader,
                           QString* error,
                           const ParseOptions& options = ParseOptions());

} // namespace htmltable

#endif // HTMLTABLEPARSER_H
