#ifndef BFC_HTMLREPORT2_H
#define BFC_HTMLREPORT2_H

#include <QString>
#include <QVector>

namespace htmlreport2 {

struct MetaItem {
    QString label;
    QString value;
};

struct StatCard {
    QString label;
    QString value;
    QString tone; // "", "diff", "mod", "left", "right", "eq", "err"
};

struct FilterChip {
    QString key;
    QString label;
    bool active = false;
};

struct ReportShell {
    QString title;
    QString subtitle;
    QVector<MetaItem> meta;
    QVector<StatCard> stats;
    QVector<FilterChip> filters;
    QString extraToolbarHtml;
    QString bodyHtml;
    QString footerNote;
    bool hasEqualRows = false;
};

QString escape(const QString& value);
QString themeCssVariables();
QString mediaThemeCssVariables();
QString render(const ReportShell& shell);

} // namespace htmlreport2

#endif // BFC_HTMLREPORT2_H
