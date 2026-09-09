#include "formatregistry.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

class FormatRegistryTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void defaultsExposeCurrentBoundaries();
    void enabledStatePersistsAndResets();

private:
    QTemporaryDir settingsDirectory_;
};

void FormatRegistryTests::initTestCase()
{
    QVERIFY(settingsDirectory_.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat,
                       QSettings::UserScope,
                       settingsDirectory_.path());
    formatregistry::reset();
}

void FormatRegistryTests::defaultsExposeCurrentBoundaries()
{
    const QVector<formatregistry::Rule> defaults = formatregistry::defaultRules();
    QCOMPARE(defaults.size(), 8);
    QCOMPARE(defaults.at(0).id, QStringLiteral("binary"));
    QCOMPARE(defaults.at(0).masks, QStringList() << QStringLiteral("*"));

    const formatregistry::Rule archive = defaults.at(4);
    QCOMPARE(archive.id, QStringLiteral("archive"));
    QCOMPARE(archive.masks, QStringList() << QStringLiteral("*.zip"));
    QVERIFY(archive.capability.contains(QStringLiteral("只读")));
    QVERIFY(archive.capability.contains(QStringLiteral("不支持跨卷")));

    QCOMPARE(formatregistry::fileDialogFilter(QStringLiteral("table")),
             QStringLiteral("CSV / TSV / HTML / XLSX 表格 (*.csv *.tsv *.tab *.txt *.html *.htm *.xlsx);;所有文件 (*)"));
    QCOMPARE(formatregistry::fileDialogFilter(QStringLiteral("missing")),
             QStringLiteral("所有文件 (*)"));
}

void FormatRegistryTests::enabledStatePersistsAndResets()
{
    QVERIFY(formatregistry::isEnabled(QStringLiteral("archive")));
    formatregistry::setEnabled(QStringLiteral("archive"), false);
    QVERIFY(!formatregistry::isEnabled(QStringLiteral("archive")));

    const QVector<formatregistry::Rule> configured = formatregistry::rules();
    QCOMPARE(configured.at(4).enabled, false);
    QVERIFY(formatregistry::isEnabled(QStringLiteral("binary")));

    formatregistry::reset();
    QVERIFY(formatregistry::isEnabled(QStringLiteral("archive")));
}

QTEST_APPLESS_MAIN(FormatRegistryTests)

#include "test_formatregistry.moc"
