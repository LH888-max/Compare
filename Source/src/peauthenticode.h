#ifndef PEAUTHENTICODE_H
#define PEAUTHENTICODE_H

#include <QString>

namespace executablecompare {

struct AuthenticodeInfo {
    bool hasEmbeddedSignature = false;
    bool parsed = false;
    QString subjectName;
    QString subjectFullDn;
    QString issuerName;
    QString serialNumberHex;
    QString thumbprintSha1;
    QString notBeforeUtc;
    QString notAfterUtc;
    QString digestAlgorithm;
    QString diagnostic;
};

// Strictly read-only inspection of an embedded Authenticode PKCS#7 certificate
// in a local PE file (no network revocation checks, no code execution).
AuthenticodeInfo inspectAuthenticodeSignature(const QString& filePath);

} // namespace executablecompare

#endif // PEAUTHENTICODE_H
