// NexusTransfer — 设备身份（自签名证书 + 私钥）与 TLS 配置
// 首次运行时使用 OpenSSL 生成 RSA-2048 密钥与 X.509 自签名证书（CN = deviceId），
// 持久化到应用数据目录；设备指纹 = 证书 DER 的 SHA-256，用于设备信任（TOFU + 配对确认）。
#pragma once

#include <QByteArray>
#include <QString>

#include <QSslCertificate>
#include <QSslConfiguration>
#include <QSslKey>

namespace nx::security {

class Identity {
public:
    Identity() = default;

    // 从目录加载，不存在则生成；失败返回 false 并写入 error
    bool loadOrCreate(const QString& dir, const QString& deviceId, const QString& deviceName,
                      QString* error = nullptr);

    bool isValid() const { return !cert_.isNull() && !key_.isNull(); }
    const QSslCertificate& certificate() const { return cert_; }
    const QSslKey& privateKey() const { return key_; }
    // 证书 DER 的 SHA-256 指纹（大写十六进制，无冒号），与 openssl x509 -fingerprint -sha256 输出一致
    const QString& fingerprint() const { return fingerprint_; }

    // 构造本端 TLS 配置（加载证书与私钥）
    QSslConfiguration serverConfiguration() const;
    QSslConfiguration clientConfiguration() const;

    // 计算任意证书的 SHA-256 指纹
    static QString fingerprintOf(const QSslCertificate& cert);

private:
    QSslCertificate cert_;
    QSslKey key_;
    QString fingerprint_;
    QString certPath_;
    QString keyPath_;
};

} // namespace nx::security
