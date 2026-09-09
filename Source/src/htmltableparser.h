#ifndef HTMLTABLEPARSER_H
#define HTMLTABLEPARSER_H

#include <QString>

namespace htmltable {

constexpr qint64 kMaximumHtmlBytes = 64ll * 1024ll * 1024ll;

bool isHtmlPath(const QString& path);
bool convertToTabSeparated(const QString& htmlPath,
                           const QString& outputPath,
                           bool hasHeader,
                           QString* error);

} // namespace htmltable

#endif // HTMLTABLEPARSER_H
