#include "registrycomparedialog.h"

#include "asynctaskhost.h"
#include "printbus.h"
#include "regsnapshot.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QVBoxLayout>

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

printbus::PrintJob buildRegistryPrintJob(
    const QString& leftPath,
    const QString& rightPath,
    const QVector<registrycompare::RegistryDifference>& differences,
    bool includeCount)
{
    QVector<QStringList> rows;
    rows.reserve(differences.size());
    for (const auto& d : differences) {
        const QString kind = d.kind == registrycompare::LeftOnly ? text("仅左侧")
            : (d.kind == registrycompare::RightOnly ? text("仅右侧") : text("已修改"));
        const QString keyCol = !d.keyPath.isEmpty() ? d.keyPath : d.identity;
        const QString valNameCol = d.identity.startsWith(QStringLiteral("K:"))
            ? text("（键）")
            : (d.identity.startsWith(QStringLiteral("D:")) ? text("（默认值）") : d.valueName);
        const QString typeCol = (!d.typeA.isEmpty() && !d.typeB.isEmpty() && d.typeA != d.typeB)
            ? (d.typeA + QStringLiteral(" → ") + d.typeB)
            : (!d.typeA.isEmpty() ? d.typeA : d.typeB);
        rows.append(QStringList{kind, keyCol, valNameCol, typeCol, d.valueA, d.valueB});
    }
    QVector<QPair<QString, QString>> meta = {
        {text("左侧来源"), leftPath},
        {text("右侧来源"), rightPath}
    };
    if (includeCount) {
        meta.append({text("差异数"), QString::number(differences.size())});
    }
    printbus::PrintJob job;
    job.title = text("注册表导出比较报告");
    job.html = printbus::buildTableHtml(
        job.title, meta,
        {text("状态"), text("键路径"), text("值名"), text("类型"), text("左侧值"), text("右侧值")},
        rows);
    job.suggestedPdfName = QStringLiteral("Compare_Registry_Report.pdf");
    return job;
}

} // namespace

void RegistryCompareDialog::promptLiveKey(bool rightSide)
{
    if (busy()) return;
    QDialog picker(this);
    picker.setObjectName(QStringLiteral("registryLiveKeyPickerDialog"));
    picker.setWindowTitle(rightSide ? text("选择右侧本机注册表键（只读快照）")
                                    : text("选择左侧本机注册表键（只读快照）"));
    picker.resize(520, 170);

    auto* layout = new QVBoxLayout(&picker);
    auto* hint = new QLabel(
        text("输入或选择要读取的本机 Windows 注册表键路径（例如 HKCU\\Software\\...）。\n"
             "提示：本功能严格只读抓取快照用于差异对比与 .reg 补丁导出，绝不修改系统注册表。"),
        &picker);
    hint->setWordWrap(true);
    auto* keyCombo = new QComboBox(&picker);
    keyCombo->setObjectName(QStringLiteral("registryLiveKeyInput"));
    keyCombo->setEditable(true);
    keyCombo->addItems({
        QStringLiteral("HKCU\\Software"),
        QStringLiteral("HKCU\\Environment"),
        QStringLiteral("HKLM\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall"),
        QStringLiteral("HKCU\\Control Panel\\Desktop")
    });
    const QString existing = (rightSide ? rightEdit_ : leftEdit_)->text().trimmed();
    if (regsnapshot::isLiveRegistryPath(existing)) {
        keyCombo->setCurrentText(existing);
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &picker);
    buttons->button(QDialogButtonBox::Ok)->setText(text("确定（只读）"));
    buttons->button(QDialogButtonBox::Cancel)->setText(text("取消"));
    connect(buttons, &QDialogButtonBox::accepted, &picker, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &picker, &QDialog::reject);

    layout->addWidget(hint);
    layout->addWidget(keyCombo);
    layout->addWidget(buttons);

    if (picker.exec() != QDialog::Accepted) return;
    const QString chosen = keyCombo->currentText().trimmed();
    QString canonicalRoot;
    QString subKey;
    QString err;
    if (!regsnapshot::parseLiveRegistryPath(chosen, &canonicalRoot, &subKey, &err)) {
        QMessageBox::warning(this, text("注册表路径无效"), err);
        return;
    }
    const QString normalized = subKey.isEmpty()
        ? (QStringLiteral("reg://") + canonicalRoot)
        : (QStringLiteral("reg://") + canonicalRoot + QLatin1Char('\\') + subKey);
    (rightSide ? rightEdit_ : leftEdit_)->setText(normalized);
    if (!leftEdit_->text().trimmed().isEmpty() && !rightEdit_->text().trimmed().isEmpty()) {
        startCompare();
    } else {
        statusLabel_->setText(text("已指定本机只读注册表路径：%1").arg(normalized));
    }
}

void RegistryCompareDialog::startCompare()
{
    if (busy()) return;
    const QString leftPath = leftEdit_->text().trimmed();
    const QString rightPath = rightEdit_->text().trimmed();
    if (leftPath.isEmpty() || rightPath.isEmpty()) {
        statusLabel_->setText(text("请先选择左右两个 .reg 文件或本机只读注册表键路径。"));
        return;
    }
    registrycompare::RegistryCompareOptions options;
    options.sortMemoryBytes = static_cast<qint64>(memorySpin_->value()) * 1024ll * 1024ll;
    options.sortTemporaryDirectory = temporaryEdit_->text().trimmed();
    clearResultBeforeCompare();
    progressBar_->setValue(0);
    statusLabel_->setText(
        (regsnapshot::isLiveRegistryPath(leftPath) || regsnapshot::isLiveRegistryPath(rightPath))
            ? text("正在只读抓取本机注册表快照并比较...")
            : text("正在读取并排序注册表条目..."));
    workflowux::setRetryState(startButton_, text("重新比较"), false);
    auto resultBox = std::make_shared<registrycompare::RegistryCompareResult>();
    taskHost_->start(
        [leftPath, rightPath, options, resultBox](
            const std::atomic_bool& canceled,
            const comparetask::AsyncTaskHost::ProgressReporter& report) {
            QTemporaryDir liveSnapDir;
            QString resolvedLeft = leftPath;
            QString resolvedRight = rightPath;
            auto cancelFn = [&canceled]() { return canceled.load(std::memory_order_acquire); };
            auto resolveLive = [&](const QString& raw, const QString& fileName,
                                   const QString& sideLabel, QString* outPath, QString* errOut) -> bool {
                if (!regsnapshot::isLiveRegistryPath(raw)) {
                    *outPath = raw;
                    return true;
                }
                if (!liveSnapDir.isValid()) {
                    *errOut = text("无法创建注册表只读快照临时目录。");
                    return false;
                }
                const QString snapFile = liveSnapDir.filePath(fileName);
                regsnapshot::LiveSnapshotOptions snapOpts;
                const regsnapshot::LiveSnapshotResult snap = regsnapshot::exportLiveKeyToRegFile(
                    raw, snapFile, snapOpts, cancelFn,
                    [&report, &sideLabel](const regsnapshot::LiveSnapshotProgress& p) {
                        report(100, 1000,
                               text("正在只读读取%1注册表：已读 %2 键 / %3 值")
                                   .arg(sideLabel).arg(p.keysRead).arg(p.valuesRead));
                    });
                if (snap.canceled) {
                    resultBox->canceled = true;
                    return false;
                }
                if (!snap.ok) {
                    *errOut = snap.error;
                    return false;
                }
                *outPath = snapFile;
                return true;
            };

            QString snapErr;
            if (!resolveLive(leftPath, QStringLiteral("left_live.reg"), text("左侧"), &resolvedLeft, &snapErr)
                || !resolveLive(rightPath, QStringLiteral("right_live.reg"), text("右侧"), &resolvedRight, &snapErr)) {
                comparetask::AsyncTaskOutcome out;
                out.ok = false;
                out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
                out.error = snapErr.isEmpty() ? text("无法读取本机注册表只读快照。") : snapErr;
                return out;
            }

            *resultBox = registrycompare::compareRegistryExports(
                resolvedLeft, resolvedRight, options, cancelFn,
                [&report](const registrycompare::RegistryProgress& progress) {
                    const quint64 total = progress.sizeA + progress.sizeB;
                    const quint64 read = progress.bytesReadA + progress.bytesReadB;
                    const int pct = total == 0 ? 0
                        : static_cast<int>(qMin<quint64>(1000, (read * 1000) / total));
                    const QString phaseName = progress.phase == registrycompare::ReadingLeft ? text("读取左侧")
                        : progress.phase == registrycompare::ReadingRight ? text("读取右侧")
                        : progress.phase == registrycompare::Sorting ? text("外部排序") : text("比较");
                    report(pct, 1000,
                           text("%1：条目 %2，差异 %3")
                               .arg(phaseName)
                               .arg(progress.entriesA + progress.entriesB)
                               .arg(progress.differencesFound));
                });
            comparetask::AsyncTaskOutcome out;
            out.ok = resultBox->ok;
            out.canceled = resultBox->canceled || canceled.load(std::memory_order_acquire);
            out.error = resultBox->error.isEmpty() ? text("无法完成注册表比较。") : resultBox->error;
            return out;
        },
        [this, resultBox](const comparetask::AsyncTaskOutcome& out) {
            if (out.canceled || resultBox->canceled) comparisonCanceled();
            else if (!out.ok || !resultBox->ok) comparisonFailed(out.error);
            else comparisonCompleted(*resultBox);
            setRunning(false);
        },
        [this](int current, int total, const QString& message) {
            progressBar_->setRange(0, total);
            progressBar_->setValue(current);
            statusLabel_->setText(message);
        });
    setRunning(true);
}

bool RegistryCompareDialog::exportPdfReport(const QString& path, QString* error) const
{
    if (!canPrint()) {
        if (error) *error = text("当前没有可导出的注册表比较结果。");
        return false;
    }
    return printbus::exportPdf(
        buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, true),
        path, error);
}

void RegistryCompareDialog::printPreview()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("打印预览"), text("请先完成注册表比较。"));
        return;
    }
    printbus::preview(
        this, buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, false));
}

void RegistryCompareDialog::promptExportPdf()
{
    if (!canPrint()) {
        QMessageBox::information(this, text("导出 PDF"), text("请先完成注册表比较。"));
        return;
    }
    printbus::promptExportPdf(
        this, buildRegistryPrintJob(leftEdit_->text(), rightEdit_->text(), result_.differences, false));
}
