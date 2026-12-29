#include "binaryreportdialog.h"
#include "formatutils.h"
#include "preferencesbus.h"
#include "printbus.h"
#include "smoothscroll.h"
#include "i18n.h"

#include <QAbstractTableModel>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSortFilterProxyModel>
#include <QTableView>
#include <QVBoxLayout>

namespace {


QString formatOffset(quint64 value)
{
    return i18n::tr("0x") + QString::number(value, 16).toUpper().rightJustified(16, QLatin1Char('0'));
}

QString differenceKind(const bincompare::DifferenceRange& difference)
{
    if (difference.lengthA == 0 && difference.lengthB > 0) return i18n::tr("仅右侧/插入");
    if (difference.lengthB == 0 && difference.lengthA > 0) return i18n::tr("仅左侧/删除");
    if (difference.lengthA == difference.lengthB) return i18n::tr("替换");
    return i18n::tr("长度变化");
}

QString sampleHex(const std::vector<unsigned char>& sample)
{
    QStringList parts;
    parts.reserve(static_cast<int>(sample.size()));
    for (unsigned char value : sample) {
        parts.append(QString::number(value, 16).toUpper().rightJustified(2, QLatin1Char('0')));
    }
    return parts.join(QLatin1Char(' '));
}

QLabel* summaryValue(const QString& value, const QString& objectName, QWidget* parent)
{
    QLabel* label = new QLabel(value, parent);
    label->setObjectName(objectName);
    label->setProperty("reportValue", true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

class BinaryDifferenceModel : public QAbstractTableModel {
public:
    explicit BinaryDifferenceModel(const QVector<bincompare::DifferenceRange>* differences,
                                   QObject* parent)
        : QAbstractTableModel(parent), differences_(differences)
    {
    }

    int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : differences_->size();
    }

    int columnCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : 8;
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid() || index.row() < 0 || index.row() >= differences_->size()) {
            return QVariant();
        }
        if (role == Qt::UserRole) return index.row();
        if (role != Qt::DisplayRole) return QVariant();
        const bincompare::DifferenceRange& difference = differences_->at(index.row());
        switch (index.column()) {
        case 0: return QString::number(index.row() + 1);
        case 1: return differenceKind(difference);
        case 2: return formatOffset(difference.offsetA);
        case 3: return formatOffset(difference.offsetB);
        case 4: return QString::number(difference.lengthA);
        case 5: return QString::number(difference.lengthB);
        case 6: return sampleHex(difference.sampleA);
        case 7: return sampleHex(difference.sampleB);
        default: return QVariant();
        }
    }

    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override
    {
        if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return QVariant();
        static const QStringList headers = {
            i18n::tr("序号"), i18n::tr("类型"), i18n::tr("左侧偏移"), i18n::tr("右侧偏移"),
            i18n::tr("左侧长度"), i18n::tr("右侧长度"), i18n::tr("左侧样本"), i18n::tr("右侧样本")
        };
        return section >= 0 && section < headers.size() ? headers.at(section) : QVariant();
    }

private:
    const QVector<bincompare::DifferenceRange>* differences_;
};

} // namespace

BinaryReportDialog::BinaryReportDialog(const binaryreport::Data& data, QWidget* parent)
    : QDialog(parent),
      data_(data),
      filterCombo_(new QComboBox(this)),
      visibleCountLabel_(new QLabel(this)),
      proxyModel_(new QSortFilterProxyModel(this)),
      table_(new QTableView(this))
{
    setObjectName(QStringLiteral("binaryReportDialog"));
    setWindowTitle(i18n::tr("差异报告"));
    PreferencesBus::bindHelpShortcut(this, QStringLiteral("binary_compare"), QStringLiteral("binary_report"));
    resize(1100, 720);
    setMinimumSize(820, 520);
    setAttribute(Qt::WA_DeleteOnClose);

    QLabel* title = new QLabel(i18n::tr("二进制差异报告"), this);
    title->setObjectName(QStringLiteral("reportTitle"));
    QLabel* status = new QLabel(binaryreport::statusName(data_.status), this);
    status->setObjectName(QStringLiteral("reportStatus"));
    status->setProperty("statusRole", true);

    QFrame* summary = new QFrame(this);
    summary->setObjectName(QStringLiteral("reportSummary"));
    summary->setProperty("unifiedGroup", true);
    QGridLayout* summaryLayout = new QGridLayout(summary);
    summaryLayout->addWidget(new QLabel(i18n::tr("比较结果"), summary), 0, 0);
    summaryLayout->addWidget(summaryValue(binaryreport::statusName(data_.status),
                                          QStringLiteral("reportResultValue"), summary), 1, 0);
    summaryLayout->addWidget(new QLabel(i18n::tr("已比较"), summary), 0, 1);
    summaryLayout->addWidget(summaryValue(formatutils::formatBytes(data_.bytesCompared),
                                          QStringLiteral("reportComparedValue"), summary), 1, 1);
    summaryLayout->addWidget(new QLabel(i18n::tr("耗时"), summary), 0, 2);
    summaryLayout->addWidget(summaryValue(QString::number(data_.elapsedMs / 1000.0, 'f', 2) + i18n::tr(" 秒"),
                                          QStringLiteral("reportElapsedValue"), summary), 1, 2);
    summaryLayout->addWidget(new QLabel(i18n::tr("平均速度"), summary), 0, 3);
    const double mibPerSecond = data_.elapsedMs == 0
        ? 0.0
        : static_cast<double>(data_.bytesCompared) * 1000.0
            / static_cast<double>(data_.elapsedMs) / (1024.0 * 1024.0);
    summaryLayout->addWidget(summaryValue(QString::number(mibPerSecond, 'f', 2) + i18n::tr(" MiB/s"),
                                          QStringLiteral("reportSpeedValue"), summary), 1, 3);
    summaryLayout->addWidget(new QLabel(i18n::tr("差异段"), summary), 0, 4);
    summaryLayout->addWidget(summaryValue(QString::number(data_.differences.size()),
                                          QStringLiteral("reportDifferenceValue"), summary), 1, 4);

    QFrame* files = new QFrame(this);
    files->setObjectName(QStringLiteral("reportFiles"));
    files->setProperty("unifiedGroup", true);
    QGridLayout* fileLayout = new QGridLayout(files);
    fileLayout->addWidget(new QLabel(i18n::tr("左侧文件"), files), 0, 0);
    QLabel* leftPathLbl = summaryValue(data_.leftPath, QStringLiteral("reportLeftPath"), files);
    leftPathLbl->setWordWrap(true);
    leftPathLbl->setToolTip(data_.leftPath);
    fileLayout->addWidget(leftPathLbl, 0, 1);
    fileLayout->addWidget(new QLabel(formatutils::formatBytes(data_.sizeA), files), 0, 2);
    fileLayout->addWidget(new QLabel(i18n::tr("右侧文件"), files), 1, 0);
    QLabel* rightPathLbl = summaryValue(data_.rightPath, QStringLiteral("reportRightPath"), files);
    rightPathLbl->setWordWrap(true);
    rightPathLbl->setToolTip(data_.rightPath);
    fileLayout->addWidget(rightPathLbl, 1, 1);
    fileLayout->addWidget(new QLabel(formatutils::formatBytes(data_.sizeB), files), 1, 2);
    fileLayout->setColumnStretch(1, 1);

    const QString warningText = binaryreport::completenessWarning(data_);
    QLabel* warning = new QLabel(warningText, this);
    warning->setObjectName(QStringLiteral("reportWarning"));
    warning->setProperty("statusRole", true);
    warning->setWordWrap(true);
    warning->setVisible(!warningText.isEmpty());

    filterCombo_->setObjectName(QStringLiteral("reportFilter"));
    filterCombo_->addItems({i18n::tr("全部类型"), i18n::tr("替换"), i18n::tr("仅右侧/插入"),
                            i18n::tr("仅左侧/删除"), i18n::tr("长度变化")});
    visibleCountLabel_->setObjectName(QStringLiteral("reportVisibleCount"));

    quint64 replacements = 0;
    quint64 insertions = 0;
    quint64 deletions = 0;
    quint64 lengthChanges = 0;
    for (const bincompare::DifferenceRange& difference : data_.differences) {
        if (difference.lengthA == 0 && difference.lengthB > 0) ++insertions;
        else if (difference.lengthB == 0 && difference.lengthA > 0) ++deletions;
        else if (difference.lengthA == difference.lengthB) ++replacements;
        else ++lengthChanges;
    }
    QLabel* typeSummary = new QLabel(
        i18n::tr("差异类型：替换 %1  ·  插入 %2  ·  删除 %3  ·  长度变化 %4    双击明细可返回左右内容定位")
            .arg(replacements).arg(insertions).arg(deletions).arg(lengthChanges), this);
    typeSummary->setObjectName(QStringLiteral("reportTypeSummary"));
    typeSummary->setProperty("role", QStringLiteral("mutedHint"));

    QLabel* scope = new QLabel(
        i18n::tr("导出范围：当前保留的二进制差异及完整性状态。支持 HTML、JSON、CSV、PDF 导出与直接打印预览。"),
        this);
    scope->setObjectName(QStringLiteral("reportExportScope"));
    scope->setProperty("role", QStringLiteral("mutedHint"));
    scope->setWordWrap(true);

    table_->setObjectName(QStringLiteral("reportDifferenceTable"));
    BinaryDifferenceModel* model = new BinaryDifferenceModel(&data_.differences, this);
    proxyModel_->setSourceModel(model);
    proxyModel_->setFilterKeyColumn(1);
    proxyModel_->setFilterCaseSensitivity(Qt::CaseSensitive);
    table_->setModel(proxyModel_);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setAlternatingRowColors(true);
    table_->verticalHeader()->setVisible(false);
    table_->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    table_->verticalHeader()->setDefaultSectionSize(26);
    table_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    table_->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    smoothscroll::install(table_);
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    const int colWidths[6] = {54, 72, 166, 166, 94, 80};
    for (int col = 0; col < 6; ++col) {
        table_->setColumnWidth(col, colWidths[col]);
    }
    table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(7, QHeaderView::Stretch);

    QPushButton* exportHtmlButton = new QPushButton(i18n::tr("导出 HTML"), this);
    QPushButton* exportJsonButton = new QPushButton(i18n::tr("导出 JSON"), this);
    QPushButton* exportCsvButton = new QPushButton(i18n::tr("导出 CSV"), this);
    QPushButton* printPreviewButton = new QPushButton(i18n::tr("打印预览..."), this);
    QPushButton* exportPdfButton = new QPushButton(i18n::tr("导出 PDF..."), this);
    exportHtmlButton->setObjectName(QStringLiteral("exportHtmlButton"));
    exportJsonButton->setObjectName(QStringLiteral("exportJsonButton"));
    exportCsvButton->setObjectName(QStringLiteral("exportCsvButton"));
    printPreviewButton->setObjectName(QStringLiteral("printPreviewButton"));
    exportPdfButton->setObjectName(QStringLiteral("exportPdfButton"));
    exportHtmlButton->setToolTip(scope->text());
    exportJsonButton->setToolTip(scope->text());
    exportCsvButton->setToolTip(scope->text());
    printPreviewButton->setToolTip(i18n::tr("打开打印预览对话框并支持直接打印"));
    exportPdfButton->setToolTip(i18n::tr("将当前二进制差异报告直接导出为 PDF 文档"));
    exportHtmlButton->setProperty("primaryAction", true);
    QDialogButtonBox* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(i18n::tr("关闭"));

    QHBoxLayout* filterLayout = new QHBoxLayout;
    filterLayout->addWidget(new QLabel(i18n::tr("筛选"), this));
    filterLayout->addWidget(filterCombo_);
    filterLayout->addWidget(visibleCountLabel_);
    filterLayout->addStretch();

    QHBoxLayout* buttonLayout = new QHBoxLayout;
    buttonLayout->addWidget(exportHtmlButton);
    buttonLayout->addWidget(exportJsonButton);
    buttonLayout->addWidget(exportCsvButton);
    buttonLayout->addWidget(printPreviewButton);
    buttonLayout->addWidget(exportPdfButton);
    buttonLayout->addStretch();
    buttonLayout->addWidget(buttons);

    QVBoxLayout* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    layout->addWidget(title);
    layout->addWidget(status);
    layout->addWidget(summary);
    layout->addWidget(files);
    layout->addWidget(warning);
    layout->addWidget(typeSummary);
    layout->addWidget(scope);
    layout->addLayout(filterLayout);
    layout->addWidget(table_, 1);
    layout->addLayout(buttonLayout);

    connect(filterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &BinaryReportDialog::applyFilter);
    connect(table_, &QTableView::doubleClicked,
            this, &BinaryReportDialog::activateCurrentDifference);
    connect(exportHtmlButton, &QPushButton::clicked, this, &BinaryReportDialog::exportHtml);
    connect(exportJsonButton, &QPushButton::clicked, this, &BinaryReportDialog::exportJson);
    connect(exportCsvButton, &QPushButton::clicked, this, &BinaryReportDialog::exportCsv);
    connect(printPreviewButton, &QPushButton::clicked, this, &BinaryReportDialog::printPreview);
    connect(exportPdfButton, &QPushButton::clicked, this, &BinaryReportDialog::exportPdf);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);

    applyFilter(0);
}

BinaryReportDialog::~BinaryReportDialog()
{
    if (table_) {
        table_->setModel(nullptr);
    }
    if (proxyModel_) {
        proxyModel_->setSourceModel(nullptr);
    }
}

void BinaryReportDialog::applyFilter(int index)
{
    const QString kind = index > 0 ? filterCombo_->itemText(index) : QString();
    proxyModel_->setFilterFixedString(kind);
    visibleCountLabel_->setText(i18n::tr("显示 %1 / %2 条")
                                .arg(proxyModel_->rowCount())
                                .arg(data_.differences.size()));
}

void BinaryReportDialog::activateCurrentDifference(const QModelIndex& index)
{
    if (!index.isValid()) return;
    const QModelIndex sourceIndex = proxyModel_->mapToSource(index);
    if (sourceIndex.isValid()) emit differenceActivated(sourceIndex.row());
}

void BinaryReportDialog::exportHtml()
{
    exportReport(QStringLiteral("html"), i18n::tr("HTML 报告 (*.html)"));
}

void BinaryReportDialog::exportJson()
{
    exportReport(QStringLiteral("json"), i18n::tr("JSON 报告 (*.json)"));
}

void BinaryReportDialog::exportCsv()
{
    exportReport(QStringLiteral("csv"), i18n::tr("CSV 报告 (*.csv)"));
}

void BinaryReportDialog::printPreview()
{
    printbus::PrintJob job;
    job.title = i18n::tr("二进制差异报告");
    job.html = binaryreport::buildHtml(data_);
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    printbus::preview(this, job);
}

void BinaryReportDialog::exportPdf()
{
    printbus::PrintJob job;
    job.title = i18n::tr("二进制差异报告");
    job.html = binaryreport::buildHtml(data_);
    job.suggestedPdfName = QStringLiteral("Compare_Binary_Report.pdf");
    QString savedPath;
    if (printbus::promptExportPdf(this, job, &savedPath)) {
        QMessageBox::information(this, i18n::tr("导出完成"),
                                 i18n::tr("PDF 差异报告已保存：\n") + QDir::toNativeSeparators(savedPath));
    }
}

void BinaryReportDialog::exportReport(const QString& extension, const QString& filter)
{
    QString path = QFileDialog::getSaveFileName(
        this, i18n::tr("导出差异报告"), i18n::tr("Compare_Difference_Report.") + extension, filter);
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().compare(extension, Qt::CaseInsensitive) != 0) {
        path += QLatin1Char('.') + extension;
    }

    QString error;
    const bool saved = extension == QLatin1String("json")
        ? binaryreport::saveJson(path, data_, &error)
        : extension == QLatin1String("csv")
            ? binaryreport::saveCsv(path, data_, &error)
            : binaryreport::saveHtml(path, data_, &error);
    if (!saved) {
        QMessageBox::warning(this, i18n::tr("导出失败"), error);
        return;
    }
    QMessageBox::information(this, i18n::tr("导出完成"),
                             i18n::tr("差异报告已保存：\n") + QDir::toNativeSeparators(path));
}
