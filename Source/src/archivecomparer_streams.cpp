#include "archivecomparer_internal.h"
#include "textcodec.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <cstring>
#include <utility>

namespace archivecompare {
namespace detail {

namespace {

QString findSystemTarExecutable()
{
#ifdef Q_OS_WIN
    const QString sysTar = QStringLiteral("C:/Windows/System32/tar.exe");
    if (QFileInfo::exists(sysTar)) return sysTar;
#endif
    return QStandardPaths::findExecutable(QStringLiteral("tar"));
}

} // namespace

bool readExact(ByteStream& stream, char* dst, qint64 len,
               CancelCallback shouldCancel,
               bool* canceled, QString* error, qint64* gotOut)
{
    qint64 got = 0;
    while (got < len) {
        const qint64 n = stream.read(dst + got, len - got, shouldCancel, canceled, error);
        if (n < 0) return false;
        if (n == 0) break;
        got += n;
    }
    if (gotOut) *gotOut = got;
    return true;
}

FileStream::FileStream(const QString& path)
    : file_(path)
{
}

bool FileStream::open(QString* error)
{
    if (!file_.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开归档文件：") + file_.fileName();
        return false;
    }
    return true;
}

qint64 FileStream::read(char* dst, qint64 maxLen,
                        CancelCallback shouldCancel,
                        bool* canceled, QString* error)
{
    if (shouldCancel && shouldCancel()) {
        if (canceled) *canceled = true;
        return -1;
    }
    const qint64 n = file_.read(dst, maxLen);
    if (n < 0) {
        if (error) *error = text("读取归档文件失败：") + file_.errorString();
        return -1;
    }
    return n;
}

GzipStream::GzipStream(const QString& path)
    : file_(path)
{
}

GzipStream::~GzipStream()
{
    if (initialized_) inflateEnd(&zs_);
}

bool GzipStream::open(QString* error)
{
    if (!file_.open(QIODevice::ReadOnly)) {
        if (error) *error = text("无法打开 GZIP 归档：") + file_.fileName();
        return false;
    }
    std::memset(&zs_, 0, sizeof(zs_));
    if (inflateInit2(&zs_, 16 + MAX_WBITS) != Z_OK) {
        if (error) *error = text("无法初始化 GZIP 解压器。");
        return false;
    }
    initialized_ = true;
    inBuf_.resize(static_cast<int>(kStreamChunk));
    return true;
}

qint64 GzipStream::read(char* dst, qint64 maxLen,
                        CancelCallback shouldCancel,
                        bool* canceled, QString* error)
{
    if (eof_) return 0;
    zs_.next_out = reinterpret_cast<Bytef*>(dst);
    zs_.avail_out = static_cast<uInt>(qMin<qint64>(maxLen, 1024 * 1024));
    while (zs_.avail_out > 0) {
        if (shouldCancel && shouldCancel()) {
            if (canceled) *canceled = true;
            return -1;
        }
        if (zs_.avail_in == 0) {
            const qint64 r = file_.read(inBuf_.data(), inBuf_.size());
            if (r < 0) {
                if (error) *error = text("读取 GZIP 文件失败：") + file_.errorString();
                return -1;
            }
            if (r == 0) {
                if (error) *error = text("GZIP 归档数据截断或格式损坏。");
                return -1;
            }
            zs_.next_in = reinterpret_cast<Bytef*>(inBuf_.data());
            zs_.avail_in = static_cast<uInt>(r);
        }
        const uInt before = zs_.avail_out;
        const int rc = inflate(&zs_, Z_NO_FLUSH);
        if (rc == Z_STREAM_END) {
            if (zs_.avail_in < 2 && !file_.atEnd()) {
                const uInt carry = zs_.avail_in;
                if (carry > 0) {
                    std::memmove(inBuf_.data(), zs_.next_in, carry);
                }
                const qint64 r = file_.read(inBuf_.data() + carry, inBuf_.size() - static_cast<int>(carry));
                if (r > 0) {
                    zs_.next_in = reinterpret_cast<Bytef*>(inBuf_.data());
                    zs_.avail_in = carry + static_cast<uInt>(r);
                }
            }
            if (zs_.avail_in >= 2 && zs_.next_in[0] == 0x1f && zs_.next_in[1] == 0x8b) {
                if (inflateReset(&zs_) != Z_OK) {
                    if (error) *error = text("重置多段 GZIP 解压状态失败。");
                    return -1;
                }
                continue;
            }
            eof_ = true;
            break;
        }
        if (rc != Z_OK && rc != Z_BUF_ERROR) {
            if (error) *error = text("GZIP 归档已损坏或不是有效的 GZIP 流。");
            return -1;
        }
        if (zs_.avail_out < before) {
            break;
        }
    }
    return static_cast<qint64>(reinterpret_cast<char*>(zs_.next_out) - dst);
}

PrefixedStream::PrefixedStream(QByteArray prefix, ByteStream* inner)
    : prefix_(std::move(prefix)), inner_(inner)
{
}

qint64 PrefixedStream::read(char* dst, qint64 maxLen,
                            CancelCallback shouldCancel,
                            bool* canceled, QString* error)
{
    if (pos_ < prefix_.size()) {
        const qint64 n = qMin<qint64>(maxLen, prefix_.size() - pos_);
        std::memcpy(dst, prefix_.constData() + pos_, static_cast<std::size_t>(n));
        pos_ += n;
        return n;
    }
    return inner_->read(dst, maxLen, shouldCancel, canceled, error);
}

bool PrefixedStream::finish(QString* error)
{
    return inner_->finish(error);
}

TarPipeStream::TarPipeStream(const QString& archivePath)
    : archivePath_(archivePath)
{
}

TarPipeStream::~TarPipeStream()
{
    if (proc_.state() != QProcess::NotRunning) {
        proc_.kill();
        proc_.waitForFinished(1000);
    }
}

bool TarPipeStream::start(QString* error)
{
    const QString tarExe = findSystemTarExecutable();
    if (tarExe.isEmpty()) {
        if (error) *error = text("未找到系统 tar 归档组件，无法读取 7z / RAR 归档。");
        return false;
    }
    const QString nativePath = QDir::toNativeSeparators(archivePath_);
    proc_.setProgram(tarExe);
    proc_.setArguments({
        QStringLiteral("-cf"), QStringLiteral("-"),
        QStringLiteral("--format=pax"),
        QStringLiteral("@") + nativePath
    });
    proc_.start(QIODevice::ReadOnly);
    if (!proc_.waitForStarted(5000)) {
        if (error) *error = text("无法启动系统归档组件读取：") + archivePath_;
        return false;
    }
    return true;
}

qint64 TarPipeStream::read(char* dst, qint64 maxLen,
                           CancelCallback shouldCancel,
                           bool* canceled, QString* error)
{
    while (true) {
        if (shouldCancel && shouldCancel()) {
            proc_.kill();
            proc_.waitForFinished(1000);
            if (canceled) *canceled = true;
            return -1;
        }
        if (proc_.bytesAvailable() > 0) {
            return proc_.read(dst, maxLen);
        }
        if (proc_.state() == QProcess::NotRunning) {
            if (proc_.bytesAvailable() > 0) {
                return proc_.read(dst, maxLen);
            }
            if (!finishedChecked_) {
                finishedChecked_ = true;
                if (proc_.exitStatus() != QProcess::NormalExit || proc_.exitCode() != 0) {
                    const QByteArray rawErr = proc_.readAllStandardError();
                    const QString detail = textcodec::decodeZipName(rawErr, 0).trimmed();
                    if (error) {
                        *error = text("无法读取归档（可能已损坏、已加密或当前系统归档组件不支持该格式）：")
                            + (detail.isEmpty() ? archivePath_ : detail);
                    }
                    return -1;
                }
            }
            return 0;
        }
        proc_.waitForReadyRead(50);
    }
}

bool TarPipeStream::finish(QString* error)
{
    if (proc_.state() != QProcess::NotRunning) {
        proc_.waitForFinished(3000);
    }
    if (!finishedChecked_) {
        finishedChecked_ = true;
        if (proc_.state() == QProcess::NotRunning
            && (proc_.exitStatus() != QProcess::NormalExit || proc_.exitCode() != 0)) {
            const QByteArray rawErr = proc_.readAllStandardError();
            const QString detail = textcodec::decodeZipName(rawErr, 0).trimmed();
            if (error) {
                *error = text("无法读取归档（可能已损坏、已加密或当前系统归档组件不支持该格式）：")
                    + (detail.isEmpty() ? archivePath_ : detail);
            }
            return false;
        }
    }
    return true;
}

} // namespace detail
} // namespace archivecompare
