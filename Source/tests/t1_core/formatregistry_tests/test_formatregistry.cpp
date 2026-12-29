#include "apppaths.h"
#include "crashdump.h"
#include "folderoperation.h"
#include "foldersync.h"
#include "formatregistry.h"
#include "formatutils.h"
#include "settingsstore.h"

#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

class FormatRegistryTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void defaults();
    void stateReset();
    void customMasksAndRouting();
    void portableIniAndFormatUtils();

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

void FormatRegistryTests::defaults()
{
    const QVector<formatregistry::Rule> defaults = formatregistry::defaultRules();
    QCOMPARE(defaults.size(), 8);
    QCOMPARE(defaults.at(0).id, QStringLiteral("binary"));
    QCOMPARE(defaults.at(0).masks, QStringList() << QStringLiteral("*"));

    const formatregistry::Rule archive = defaults.at(4);
    QCOMPARE(archive.id, QStringLiteral("archive"));
    QCOMPARE(archive.masks, QStringList()
                                << QStringLiteral("*.zip")
                                << QStringLiteral("*.tar")
                                << QStringLiteral("*.tar.gz")
                                << QStringLiteral("*.tgz")
                                << QStringLiteral("*.gz")
                                << QStringLiteral("*.tar.bz2")
                                << QStringLiteral("*.tbz2")
                                << QStringLiteral("*.tar.xz")
                                << QStringLiteral("*.txz")
                                << QStringLiteral("*.tar.zst")
                                << QStringLiteral("*.tzst")
                                << QStringLiteral("*.zst")
                                << QStringLiteral("*.tar.lz4")
                                << QStringLiteral("*.lz4")
                                << QStringLiteral("*.7z")
                                << QStringLiteral("*.rar"));
    QVERIFY(archive.capability.contains(QStringLiteral("只读")));
    QVERIFY(archive.capability.contains(QStringLiteral("不支持跨卷")));

    QCOMPARE(formatregistry::fileDialogFilter(QStringLiteral("table")),
             QStringLiteral("CSV / TSV / JSONL / HTML / XLSX / XLSM / XLS / ODS / SQLite 表格 (*.csv *.tsv *.tab *.txt *.jsonl *.ndjson *.html *.htm *.xlsx *.xlsm *.xls *.ods *.sqlite *.sqlite3 *.db);;所有文件 (*)"));
    QCOMPARE(formatregistry::fileDialogFilter(QStringLiteral("missing")),
             QStringLiteral("所有文件 (*)"));
}

void FormatRegistryTests::stateReset()
{
    QVERIFY(formatregistry::isEnabled(QStringLiteral("archive")));
    formatregistry::setEnabled(QStringLiteral("archive"), false);
    QVERIFY(!formatregistry::isEnabled(QStringLiteral("archive")));

    const QVector<formatregistry::Rule> configured = formatregistry::rules();
    QCOMPARE(configured.at(4).enabled, false);
    QVERIFY(formatregistry::isEnabled(QStringLiteral("binary")));

    formatregistry::reset();
    QVERIFY(formatregistry::isEnabled(QStringLiteral("archive")));

    // V5.4-3: Smart file-type workflow routing
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.xlsx"), QStringLiteral("b.csv")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.xlsm"), QStringLiteral("b.xlsm")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.ods"), QStringLiteral("b.ods")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.xlsm"), QStringLiteral("b.ods")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.txt"), QStringLiteral("b.cpp")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.png"), QStringLiteral("b.jpg")),
             QStringLiteral("image"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.zip"), QStringLiteral("b.zip")),
             QStringLiteral("archive"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.tar.gz"), QStringLiteral("b.7z")),
             QStringLiteral("archive"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.tar.bz2"), QStringLiteral("b.tbz2")),
             QStringLiteral("archive"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.tar.xz"), QStringLiteral("b.txz")),
             QStringLiteral("archive"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.rar"), QStringLiteral("b.tar")),
             QStringLiteral("archive"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.exe"), QStringLiteral("b.dll")),
             QStringLiteral("executable"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.mp3"), QStringLiteral("b.wav")),
             QStringLiteral("media"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.wma"), QStringLiteral("b.aiff")),
             QStringLiteral("media"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.ape"), QStringLiteral("b.wv")),
             QStringLiteral("media"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.reg"), QStringLiteral("b.reg")),
             QStringLiteral("registry"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.bin"), QStringLiteral("b.bin")),
             QStringLiteral("binary"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.txt"), QStringLiteral("b.bin")),
             QStringLiteral("binary"));
    // v6.1.0-1: HTML should route to text (not table), and cross-extension text files should route to text
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.html"), QStringLiteral("b.htm")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.txt"), QStringLiteral("b.csv")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.reg"), QStringLiteral("b.txt")),
             QStringLiteral("text"));
    // v6.6.0-1: .docx/.pdf/.jsonc route to text, .svg routes to image
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.docx"), QStringLiteral("b.docx")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.pdf"), QStringLiteral("b.pdf")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.docx"), QStringLiteral("b.txt")),
             QStringLiteral("text"));
    // v7.8.0: .xls routes to table; .pptx/.odt/.rtf route to text; legacy .doc/.ppt remain binary
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.xls"), QStringLiteral("b.xls")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.xls"), QStringLiteral("b.xlsx")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.xls"), QStringLiteral("b.csv")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.pptx"), QStringLiteral("b.pptx")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.odt"), QStringLiteral("b.odt")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.rtf"), QStringLiteral("b.rtf")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.pptx"), QStringLiteral("b.txt")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.rtf"), QStringLiteral("b.md")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.doc"), QStringLiteral("b.doc")),
             QStringLiteral("binary"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.ppt"), QStringLiteral("b.ppt")),
             QStringLiteral("binary"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.jsonc"), QStringLiteral("b.jsonc")),
             QStringLiteral("text"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.svg"), QStringLiteral("b.svg")),
             QStringLiteral("image"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.svg"), QStringLiteral("b.png")),
             QStringLiteral("image"));
    QVERIFY(formatregistry::fileDialogFilter(QStringLiteral("picture")).contains(QStringLiteral("*.svg")));
    {
        QTemporaryDir sampleDir;
        QVERIFY(sampleDir.isValid());
        const QString customA = sampleDir.filePath(QStringLiteral("left.customtext"));
        const QString customB = sampleDir.filePath(QStringLiteral("right.othertext"));
        QFile fa(customA), fb(customB);
        QVERIFY(fa.open(QIODevice::WriteOnly));
        QVERIFY(fb.open(QIODevice::WriteOnly));
        fa.write("hello world\n");
        fb.write("hello compare\n");
        fa.close();
        fb.close();
        QCOMPARE(formatregistry::routeWorkflow(customA, customB), QStringLiteral("text"));
        QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.txt"), customB), QStringLiteral("text"));
    }

    formatregistry::setEnabled(QStringLiteral("table"), false);
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.xlsx"), QStringLiteral("b.xlsx")),
             QStringLiteral("binary"));
    formatregistry::reset();
}

void FormatRegistryTests::customMasksAndRouting()
{
    formatregistry::reset();

    // Mask string parsing: spaces, semicolons, commas, duplicates, bare extensions
    QCOMPARE(formatregistry::parseMaskString(QStringLiteral("*.MYCSV; .tsv, *.mycsv  data_*.tab")),
             QStringList() << QStringLiteral("*.mycsv")
                           << QStringLiteral("*.tsv")
                           << QStringLiteral("data_*.tab"));

    // Adding a custom mask to table routes *.mycsv -> table while keeping .html -> text
    QStringList tableMasks = formatregistry::defaultMasks(QStringLiteral("table"));
    tableMasks.append(QStringLiteral("*.mycsv"));
    formatregistry::setMasks(QStringLiteral("table"), tableMasks);
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.mycsv"), QStringLiteral("b.mycsv")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.html"), QStringLiteral("b.htm")),
             QStringLiteral("text"));
    QVERIFY(formatregistry::fileDialogFilter(QStringLiteral("table")).contains(QStringLiteral("*.mycsv")));

    // Removing *.png from picture suppresses image routing for PNG while keeping JPG
    QStringList picMasks = formatregistry::defaultMasks(QStringLiteral("picture"));
    picMasks.removeAll(QStringLiteral("*.png"));
    formatregistry::setMasks(QStringLiteral("picture"), picMasks);
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.png"), QStringLiteral("b.png")),
             QStringLiteral("binary"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.jpg"), QStringLiteral("b.jpg")),
             QStringLiteral("image"));

    // Binary fallback rule cannot be narrowed away from "*"
    formatregistry::setMasks(QStringLiteral("binary"), QStringList() << QStringLiteral("*.bin"));
    QCOMPARE(formatregistry::rules().at(0).masks, QStringList() << QStringLiteral("*"));

    // Resetting masks restores factory defaults
    formatregistry::resetMasks();
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.png"), QStringLiteral("b.png")),
             QStringLiteral("image"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.mycsv"), QStringLiteral("b.mycsv")),
             QStringLiteral("binary"));
    // v7.0.0-3: JSONL/NDJSON and SQLite route directly to table workflow
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.jsonl"), QStringLiteral("b.jsonl")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.ndjson"), QStringLiteral("b.ndjson")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.sqlite"), QStringLiteral("b.sqlite")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.sqlite3"), QStringLiteral("b.sqlite3")),
             QStringLiteral("table"));
    QCOMPARE(formatregistry::routeWorkflow(QStringLiteral("a.db"), QStringLiteral("b.db")),
             QStringLiteral("table"));

    // v7.1.0-2: Existing .db files must pass SQLite 3 magic sniffing before routing to table compare.
    {
        QTemporaryDir probeDir;
        QVERIFY(probeDir.isValid());
        const QString thumbsA = probeDir.filePath(QStringLiteral("Thumbs_a.db"));
        const QString thumbsB = probeDir.filePath(QStringLiteral("Thumbs_b.db"));
        const QByteArray oleHeader("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1""not-sqlite-data", 23);
        for (const QString& p : {thumbsA, thumbsB}) {
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(oleHeader);
        }
        QCOMPARE(formatregistry::routeWorkflow(thumbsA, thumbsB), QStringLiteral("binary"));

        const QString sqlA = probeDir.filePath(QStringLiteral("real_a.db"));
        const QString sqlB = probeDir.filePath(QStringLiteral("real_b.db"));
        const QByteArray magicHeader("SQLite format 3\0" "0123456789abcdef", 32);
        for (const QString& p : {sqlA, sqlB}) {
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(magicHeader);
        }
        QCOMPARE(formatregistry::routeWorkflow(sqlA, sqlB), QStringLiteral("table"));
    }

    formatregistry::reset();
}

void FormatRegistryTests::portableIniAndFormatUtils()
{
    // Verify single-source formatutils::formatBytes
    QCOMPARE(formatutils::formatBytes(static_cast<qint64>(-1)), QStringLiteral("-"));
    QCOMPARE(formatutils::formatBytes(static_cast<qint64>(512)), QStringLiteral("512 B"));
    QCOMPARE(formatutils::formatBytes(static_cast<quint64>(2048), formatutils::ByteUnitStyle::Iec, 2),
             QStringLiteral("2.00 KiB"));
    QCOMPARE(formatutils::formatBytes(static_cast<quint64>(2048), formatutils::ByteUnitStyle::Short, 1),
             QStringLiteral("2.0 KB"));

    // Verify portable.flag auto-detection beside executable directory
    QTemporaryDir flagProbeDir;
    QVERIFY(flagProbeDir.isValid());
    QVERIFY(apppaths::detectPortableIniForDir(flagProbeDir.path()).isEmpty());
    {
        QFile flagFile(flagProbeDir.filePath(QStringLiteral("portable.flag")));
        QVERIFY(flagFile.open(QIODevice::WriteOnly));
        flagFile.write("# portable\n");
    }
    QCOMPARE(apppaths::detectPortableIniForDir(flagProbeDir.path()),
             QDir::cleanPath(flagProbeDir.filePath(QStringLiteral("Compare.ini"))));

    // Verify portable INI mode isolates all settingsstore/formatregistry & local data dirs
    QTemporaryDir portableDir;
    QVERIFY(portableDir.isValid());
    const QString iniPath = portableDir.filePath(QStringLiteral("Compare.ini"));
    settingsstore::setPortableConfigPath(iniPath);
    QVERIFY(settingsstore::isPortableMode());
    QCOMPARE(settingsstore::portableConfigPath(), QDir::cleanPath(iniPath));
    const QString expectedDataDir = QDir::cleanPath(portableDir.filePath(QStringLiteral("data")));
    QCOMPARE(settingsstore::portableDataDir(), expectedDataDir);
    QCOMPARE(apppaths::appLocalDataDir(), expectedDataDir);
    QVERIFY(foldersync::syncStatePath(QStringLiteral("C:/a"), QStringLiteral("C:/b")).startsWith(expectedDataDir));
    QVERIFY(folderoperation::journalPath(QStringLiteral("C:/a"), QStringLiteral("C:/b")).startsWith(expectedDataDir));
    QVERIFY(crashdump::dumpDirectory().startsWith(expectedDataDir));

    formatregistry::setEnabled(QStringLiteral("media"), false);
    QVERIFY(!formatregistry::isEnabled(QStringLiteral("media")));
    QVERIFY(QFileInfo::exists(iniPath));

    settingsstore::setPortableConfigPath(QString());
    QVERIFY(!settingsstore::isPortableMode());
    QVERIFY(settingsstore::portableDataDir().isEmpty());
    QVERIFY(!apppaths::appLocalDataDir().startsWith(expectedDataDir));
    QVERIFY(formatregistry::isEnabled(QStringLiteral("media")));

    // v7.9.0: zero-disk-I/O single-source filename workflow classification for folder list icons
    QCOMPARE(formatregistry::classifyFileNameWorkflow(QStringLiteral("main.cpp")), QStringLiteral("text"));
    QCOMPARE(formatregistry::classifyFileNameWorkflow(QStringLiteral("sales.csv")), QStringLiteral("table"));
    QCOMPARE(formatregistry::classifyFileNameWorkflow(QStringLiteral("photo.png")), QStringLiteral("image"));
    QCOMPARE(formatregistry::classifyFileNameWorkflow(QStringLiteral("bundle.zip")), QStringLiteral("archive"));
    QCOMPARE(formatregistry::classifyFileNameWorkflow(QStringLiteral("app.exe")), QStringLiteral("executable"));
    QCOMPARE(formatregistry::classifyFileNameWorkflow(QStringLiteral("track.mp3")), QStringLiteral("media"));
    QCOMPARE(formatregistry::classifyFileNameWorkflow(QStringLiteral("settings.reg")), QStringLiteral("registry"));
    QCOMPARE(formatregistry::classifyFileNameWorkflow(QStringLiteral("raw.bin")), QStringLiteral("binary"));
}

QTEST_APPLESS_MAIN(FormatRegistryTests)

#include "test_formatregistry.moc"
