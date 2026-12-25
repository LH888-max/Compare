#include "peauthenticode.h"

#include <QByteArray>
#include <QDateTime>
#include <QTimeZone>

#ifdef Q_OS_WIN
#include <windows.h>
#include <wincrypt.h>
#endif

namespace {

QString text(const char* value)
{
    return QString::fromUtf8(value);
}

#ifdef Q_OS_WIN

QString formatFileTimeUtc(const FILETIME& ft)
{
    SYSTEMTIME st = {};
    if (!FileTimeToSystemTime(&ft, &st)) {
        return QString();
    }
    const QDate date(st.wYear, st.wMonth, st.wDay);
    const QTime time(st.wHour, st.wMinute, st.wSecond);
    if (!date.isValid() || !time.isValid()) {
        return QString();
    }
    return QDateTime(date, time, QTimeZone::utc()).toString(Qt::ISODate);
}

QString hashOidName(const char* oid)
{
    if (!oid) return QString();
    const QByteArray raw(oid);
    if (raw == "2.16.840.1.101.3.4.2.1" || raw == "1.2.840.113549.1.1.11") {
        return QStringLiteral("SHA-256");
    }
    if (raw == "2.16.840.1.101.3.4.2.2" || raw == "1.2.840.113549.1.1.12") {
        return QStringLiteral("SHA-384");
    }
    if (raw == "2.16.840.1.101.3.4.2.3" || raw == "1.2.840.113549.1.1.13") {
        return QStringLiteral("SHA-512");
    }
    if (raw == "1.3.14.3.2.26" || raw == "1.2.840.113549.1.1.5") {
        return QStringLiteral("SHA-1");
    }
    return QString::fromLatin1(raw);
}

QString certSimpleName(PCCERT_CONTEXT cert, DWORD flags)
{
    const DWORD chars = CertGetNameStringW(
        cert, CERT_NAME_SIMPLE_DISPLAY_TYPE, flags, nullptr, nullptr, 0);
    if (chars <= 1) return QString();
    std::wstring buf(chars, L'\0');
    if (CertGetNameStringW(
            cert, CERT_NAME_SIMPLE_DISPLAY_TYPE, flags, nullptr, buf.data(), chars) <= 1) {
        return QString();
    }
    return QString::fromWCharArray(buf.c_str());
}

QString certFullSubjectDn(PCCERT_CONTEXT cert)
{
    if (!cert || !cert->pCertInfo) return QString();
    const DWORD chars = CertNameToStrW(
        X509_ASN_ENCODING, &cert->pCertInfo->Subject,
        CERT_X500_NAME_STR | CERT_NAME_STR_REVERSE_FLAG, nullptr, 0);
    if (chars <= 1) return QString();
    std::wstring buf(chars, L'\0');
    if (CertNameToStrW(
            X509_ASN_ENCODING, &cert->pCertInfo->Subject,
            CERT_X500_NAME_STR | CERT_NAME_STR_REVERSE_FLAG, buf.data(), chars) <= 1) {
        return QString();
    }
    return QString::fromWCharArray(buf.c_str());
}

QString formatSerialBigEndian(const CRYPT_INTEGER_BLOB& blob)
{
    if (!blob.pbData || blob.cbData == 0 || blob.cbData > 64) return QString();
    QString out;
    out.reserve(static_cast<int>(blob.cbData) * 2);
    for (int i = static_cast<int>(blob.cbData) - 1; i >= 0; --i) {
        out += QString::number(blob.pbData[i], 16).toUpper().rightJustified(2, QLatin1Char('0'));
    }
    return out;
}

QString certThumbprintSha1(PCCERT_CONTEXT cert)
{
    BYTE digest[20] = {};
    DWORD digestLen = sizeof(digest);
    if (!CertGetCertificateContextProperty(cert, CERT_SHA1_HASH_PROP_ID, digest, &digestLen)
        || digestLen == 0) {
        return QString();
    }
    QString out;
    out.reserve(static_cast<int>(digestLen) * 2);
    for (DWORD i = 0; i < digestLen; ++i) {
        out += QString::number(digest[i], 16).toUpper().rightJustified(2, QLatin1Char('0'));
    }
    return out;
}

#endif

} // namespace

namespace executablecompare {

AuthenticodeInfo inspectAuthenticodeSignature(const QString& filePath)
{
    AuthenticodeInfo info;
#ifdef Q_OS_WIN
    const std::wstring widePath = filePath.toStdWString();
    DWORD encoding = 0;
    DWORD contentType = 0;
    DWORD formatType = 0;
    HCERTSTORE hStore = nullptr;
    HCRYPTMSG hMsg = nullptr;
    if (!CryptQueryObject(CERT_QUERY_OBJECT_FILE,
                          widePath.c_str(),
                          CERT_QUERY_CONTENT_FLAG_PKCS7_SIGNED_EMBED,
                          CERT_QUERY_FORMAT_FLAG_BINARY,
                          0,
                          &encoding,
                          &contentType,
                          &formatType,
                          &hStore,
                          &hMsg,
                          nullptr)) {
        info.diagnostic = text("无法解析内嵌 PKCS#7 证书结构");
        return info;
    }

    struct HandleGuard {
        HCERTSTORE store = nullptr;
        HCRYPTMSG msg = nullptr;
        PCCERT_CONTEXT cert = nullptr;
        ~HandleGuard()
        {
            if (cert) CertFreeCertificateContext(cert);
            if (store) CertCloseStore(store, 0);
            if (msg) CryptMsgClose(msg);
        }
    } guard{hStore, hMsg, nullptr};

    info.hasEmbeddedSignature = true;

    DWORD signerInfoSize = 0;
    if (!CryptMsgGetParam(hMsg, CMSG_SIGNER_INFO_PARAM, 0, nullptr, &signerInfoSize)
        || signerInfoSize == 0 || signerInfoSize > 1024u * 1024u) {
        info.diagnostic = text("签名消息中缺少签名者信息");
        return info;
    }
    QByteArray signerBuf(static_cast<int>(signerInfoSize), '\0');
    if (!CryptMsgGetParam(hMsg, CMSG_SIGNER_INFO_PARAM, 0, signerBuf.data(), &signerInfoSize)) {
        info.diagnostic = text("读取签名者信息失败");
        return info;
    }
    const auto* signerInfo = reinterpret_cast<const CMSG_SIGNER_INFO*>(signerBuf.constData());
    info.digestAlgorithm = hashOidName(signerInfo->HashAlgorithm.pszObjId);

    CERT_INFO searchInfo = {};
    searchInfo.Issuer = signerInfo->Issuer;
    searchInfo.SerialNumber = signerInfo->SerialNumber;
    guard.cert = CertFindCertificateInStore(
        hStore,
        X509_ASN_ENCODING | PKCS_7_ASN_ENCODING,
        0,
        CERT_FIND_SUBJECT_CERT,
        &searchInfo,
        nullptr);
    if (!guard.cert || !guard.cert->pCertInfo) {
        info.diagnostic = text("签名证书存储中未找到匹配的签名者证书");
        return info;
    }

    info.subjectName = certSimpleName(guard.cert, 0);
    info.subjectFullDn = certFullSubjectDn(guard.cert);
    info.issuerName = certSimpleName(guard.cert, CERT_NAME_ISSUER_FLAG);
    info.serialNumberHex = formatSerialBigEndian(guard.cert->pCertInfo->SerialNumber);
    info.thumbprintSha1 = certThumbprintSha1(guard.cert);
    info.notBeforeUtc = formatFileTimeUtc(guard.cert->pCertInfo->NotBefore);
    info.notAfterUtc = formatFileTimeUtc(guard.cert->pCertInfo->NotAfter);
    info.parsed = true;
#else
    Q_UNUSED(filePath);
    info.diagnostic = text("仅 Windows 平台支持读取 Authenticode 证书");
#endif
    return info;
}

} // namespace executablecompare
