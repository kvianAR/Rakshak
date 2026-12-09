// SPDX-License-Identifier: GPL-3.0-only
#include "rakshakrelayqueue.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QSaveFile>
#include <QtEndian>
#include <memory>
#include <openssl/evp.h>
#include <openssl/rand.h>

namespace
{
constexpr int NonceSize = 12;
constexpr int TagSize = 16;
constexpr int MaxTextSize = 1024 * 1024;
constexpr qint64 LifetimeSeconds = 24 * 60 * 60;
using Context = std::unique_ptr<EVP_CIPHER_CTX, decltype(&EVP_CIPHER_CTX_free)>;

unsigned char *bytes(QByteArray &value)
{
    return reinterpret_cast<unsigned char *>(value.data());
}

const unsigned char *bytes(const QByteArray &value)
{
    return reinterpret_cast<const unsigned char *>(value.constData());
}

QByteArray key(const QByteArray &secret)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(QByteArrayView("rakshak/offline-text/v1/"));
    hash.addData(secret);
    return hash.result();
}
}

bool RakshakRelayQueue::save(const QString &path, const QByteArray &secret, const QString &text)
{
    const auto utf8 = text.toUtf8();
    if (secret.isEmpty() || utf8.isEmpty() || utf8.size() > MaxTextSize) {
        return false;
    }
    QByteArray plain(sizeof(qint64), Qt::Uninitialized);
    qToBigEndian(QDateTime::currentSecsSinceEpoch(), plain.data());
    plain.append(utf8);
    QByteArray nonce(NonceSize, Qt::Uninitialized);
    QByteArray tag(TagSize, Qt::Uninitialized);
    QByteArray encrypted(plain.size() + EVP_MAX_BLOCK_LENGTH, Qt::Uninitialized);
    const auto derived = key(secret);
    const Context context(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int written = 0;
    int final = 0;
    if (!context || RAND_bytes(bytes(nonce), NonceSize) != 1
        || EVP_EncryptInit_ex(context.get(), EVP_aes_256_gcm(), nullptr, bytes(derived), bytes(nonce)) != 1
        || EVP_EncryptUpdate(context.get(), bytes(encrypted), &written, bytes(plain), int(plain.size())) != 1
        || EVP_EncryptFinal_ex(context.get(), bytes(encrypted) + written, &final) != 1
        || EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_GET_TAG, TagSize, tag.data()) != 1) {
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || !file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        return false;
    }
    const auto packet = nonce + tag + encrypted.left(written + final);
    return file.write(packet) == packet.size() && file.commit();
}

QString RakshakRelayQueue::read(const QString &path, const QByteArray &secret)
{
    QFile file(path);
    constexpr int HeaderSize = NonceSize + TagSize;
    constexpr int TimestampSize = sizeof(qint64);
    if (secret.isEmpty() || !file.open(QIODevice::ReadOnly) || file.size() <= HeaderSize + TimestampSize
        || file.size() > HeaderSize + TimestampSize + MaxTextSize) {
        return {};
    }
    QByteArray packet = file.readAll();
    if (packet.size() <= HeaderSize + TimestampSize || packet.size() > HeaderSize + TimestampSize + MaxTextSize) {
        return {};
    }
    const auto derived = key(secret);
    QByteArray plain(packet.size(), Qt::Uninitialized);
    const Context context(EVP_CIPHER_CTX_new(), EVP_CIPHER_CTX_free);
    int written = 0;
    int final = 0;
    if (!context || EVP_DecryptInit_ex(context.get(), EVP_aes_256_gcm(), nullptr, bytes(derived), bytes(packet)) != 1
        || EVP_DecryptUpdate(context.get(), bytes(plain), &written, bytes(packet) + HeaderSize, int(packet.size()) - HeaderSize) != 1
        || EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_SET_TAG, TagSize, bytes(packet) + NonceSize) != 1
        || EVP_DecryptFinal_ex(context.get(), bytes(plain) + written, &final) != 1 || written + final <= TimestampSize) {
        return {};
    }
    const auto age = QDateTime::currentSecsSinceEpoch() - qFromBigEndian<qint64>(plain.constData());
    if (age < 0 || age >= LifetimeSeconds) {
        return {};
    }
    return QString::fromUtf8(plain.constData() + TimestampSize, written + final - TimestampSize);
}
