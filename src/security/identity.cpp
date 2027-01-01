#include "security/identity.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSslSocket>

#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <memory>

#include "core/crypto.hpp"

namespace nx::security {

namespace {

QString opensslError() {
    return QStringLiteral("OpenSSL error");
}

bool generateSelfSigned(const QString& certPath, const QString& keyPath, const QString& cn,
                        QString* error) {
    EVP_PKEY* pkey = EVP_RSA_gen(2048);
    if (!pkey) {
        if (error) *error = QStringLiteral("无法生成 RSA 密钥");
        return false;
    }

    X509* x509 = X509_new();
    if (!x509) {
        EVP_PKEY_free(pkey);
        if (error) *error = QStringLiteral("无法创建 X509 结构");
        return false;
    }
    X509_set_version(x509, 2);
    static unsigned char serialBytes[16];
    RAND_bytes(serialBytes, sizeof(serialBytes));
    serialBytes[0] &= 0x7F;
    BIGNUM* bn = BN_bin2bn(serialBytes, sizeof(serialBytes), nullptr);
    BN_to_ASN1_INTEGER(bn, X509_get_serialNumber(x509));
    BN_free(bn);

    X509_gmtime_adj(X509_getm_notBefore(x509), 0);
    X509_gmtime_adj(X509_getm_notAfter(x509), 60L * 60 * 24 * 3650); // 10 年
    X509_set_pubkey(x509, pkey);

    X509_NAME* name = X509_get_subject_name(x509);
    const QByteArray cnUtf8 = cn.toUtf8();
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_UTF8,
                               reinterpret_cast<const unsigned char*>(cnUtf8.constData()), -1, -1, 0);
    X509_NAME_add_entry_by_txt(name, "O", MBSTRING_UTF8,
                               reinterpret_cast<const unsigned char*>("NexusTransfer"), -1, -1, 0);
    X509_set_issuer_name(x509, name);

    // SAN：CN 作为 DNS 名，便于将来做主机名校验扩展
    X509V3_CTX ctx;
    X509V3_set_ctx_nodb(&ctx);
    X509V3_set_ctx(&ctx, x509, x509, nullptr, nullptr, 0);
    const QByteArray san = "DNS:" + cnUtf8;
    X509_EXTENSION* ext = X509V3_EXT_conf_nid(nullptr, &ctx, NID_subject_alt_name, san.constData());
    if (ext) {
        X509_add_ext(x509, ext, -1);
        X509_EXTENSION_free(ext);
    }

    const bool signedOk = X509_sign(x509, pkey, EVP_sha256()) > 0;
    if (!signedOk) {
        X509_free(x509);
        EVP_PKEY_free(pkey);
        if (error) *error = QStringLiteral("证书签名失败");
        return false;
    }

    // 写私钥（PKCS#8 PEM）
    BIO* keyBio = BIO_new(BIO_s_mem());
    PEM_write_bio_PrivateKey(keyBio, pkey, nullptr, nullptr, 0, nullptr, nullptr);
    char* keyData = nullptr;
    const long keyLen = BIO_get_mem_data(keyBio, &keyData);
    QByteArray keyPem(keyData, static_cast<int>(keyLen));
    BIO_free(keyBio);

    // 写证书 PEM
    BIO* certBio = BIO_new(BIO_s_mem());
    PEM_write_bio_X509(certBio, x509);
    char* certData = nullptr;
    const long certLen = BIO_get_mem_data(certBio, &certData);
    QByteArray certPem(certData, static_cast<int>(certLen));
    BIO_free(certBio);

    X509_free(x509);
    EVP_PKEY_free(pkey);

    QFile kf(keyPath);
    if (!kf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QStringLiteral("无法写入私钥文件");
        return false;
    }
    kf.write(keyPem);
    kf.close();
    kf.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    QFile cf(certPath);
    if (!cf.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = QStringLiteral("无法写入证书文件");
        return false;
    }
    cf.write(certPem);
    cf.close();
    return true;
}

} // namespace

bool Identity::loadOrCreate(const QString& dir, const QString& deviceId, const QString& deviceName,
                            QString* error) {
    QDir d(dir);
    if (!d.exists() && !d.mkpath(QStringLiteral("."))) {
        if (error) *error = QStringLiteral("无法创建目录: ") + dir;
        return false;
    }
    certPath_ = d.filePath(QStringLiteral("identity.crt"));
    keyPath_ = d.filePath(QStringLiteral("identity.key"));

    const bool certExists = QFileInfo::exists(certPath_);
    const bool keyExists = QFileInfo::exists(keyPath_);
    if (!certExists || !keyExists) {
        // 以设备 ID 作为 CN，保证同目录重复生成时证书主题稳定
        QString cn = deviceId.isEmpty() ? deviceName : deviceId;
        cn.replace(QStringLiteral(" "), QStringLiteral("-"));
        if (!generateSelfSigned(certPath_, keyPath_, cn, error)) return false;
    }

    QFile cf(certPath_);
    QFile kf(keyPath_);
    if (!cf.open(QIODevice::ReadOnly) || !kf.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("无法读取身份文件");
        return false;
    }
    const QByteArray certPem = cf.readAll();
    const QByteArray keyPem = kf.readAll();
    cf.close();
    kf.close();

    cert_ = QSslCertificate(certPem, QSsl::Pem);
    key_ = QSslKey(keyPem, QSsl::Rsa, QSsl::Pem);
    if (cert_.isNull() || key_.isNull()) {
        if (error) *error = QStringLiteral("身份证书或私钥解析失败");
        return false;
    }
    fingerprint_ = fingerprintOf(cert_);
    return true;
}

QString Identity::fingerprintOf(const QSslCertificate& cert) {
    const QByteArray digest = cert.digest(QCryptographicHash::Sha256);
    const std::string hex = crypto::toHex(reinterpret_cast<const uint8_t*>(digest.constData()),
                                          static_cast<std::size_t>(digest.size()));
    return QString::fromStdString(hex).toUpper();
}

QSslConfiguration Identity::serverConfiguration() const {
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setLocalCertificate(cert_);
    cfg.setPrivateKey(key_);
    cfg.setPeerVerifyMode(QSslSocket::VerifyNone);
    cfg.setProtocol(QSsl::TlsV1_2OrLater);
    return cfg;
}

QSslConfiguration Identity::clientConfiguration() const {
    // 自签名证书无法通过 CA 链校验，TLS 层使用 QueryPeer（不中断握手），
    // 由应用层强制校验对端证书 SHA-256 指纹（TOFU + 配对码确认）完成身份认证。
    QSslConfiguration cfg = QSslConfiguration::defaultConfiguration();
    cfg.setLocalCertificate(cert_);
    cfg.setPrivateKey(key_);
    cfg.setPeerVerifyMode(QSslSocket::QueryPeer);
    cfg.setProtocol(QSsl::TlsV1_2OrLater);
    return cfg;
}

} // namespace nx::security
