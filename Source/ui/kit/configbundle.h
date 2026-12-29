#ifndef BFC_CONFIGBUNDLE_H
#define BFC_CONFIGBUNDLE_H

#include <QJsonObject>
#include <QString>

namespace configbundle {

struct ImportSummary {
    bool appliedAppearance = false;
    int appliedPaletteColors = 0;
    int appliedShortcuts = 0;
    int appliedFormats = 0;
    int appliedConverters = 0;
    int disabledConverters = 0;
    int appliedSessionDefaults = 0;
};

QJsonObject exportBundleJson();

bool saveBundleFile(const QString& path, QString* error = nullptr);

bool applyBundleJson(const QJsonObject& root,
                     ImportSummary* summary = nullptr,
                     QString* error = nullptr);

bool loadBundleFile(const QString& path,
                    ImportSummary* summary = nullptr,
                    QString* error = nullptr);

} // namespace configbundle

#endif // BFC_CONFIGBUNDLE_H
