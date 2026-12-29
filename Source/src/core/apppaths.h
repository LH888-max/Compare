#ifndef BFC_APPPATHS_H
#define BFC_APPPATHS_H

#include <QString>

namespace apppaths {

void setPortableConfigOverride(const QString& iniPath);
QString detectPortableIniForDir(const QString& appDir);
QString portableConfigPath();
bool isPortableMode();
QString portableBaseDir();
QString appLocalDataDir();

} // namespace apppaths

#endif // BFC_APPPATHS_H
