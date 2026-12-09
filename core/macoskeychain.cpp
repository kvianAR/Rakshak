// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "macoskeychain.h"

#include <QCryptographicHash>
#include <Security/Security.h>

namespace
{
CFMutableDictionaryRef keyQuery(const QString &profilePath)
{
    const QByteArray digest = QCryptographicHash::hash(profilePath.toUtf8(), QCryptographicHash::Sha256).toHex();
    const auto account = CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8 *>(digest.constData()), digest.size(), kCFStringEncodingASCII, false);
    auto query = CFDictionaryCreateMutable(nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFDictionarySetValue(query, kSecClass, kSecClassGenericPassword);
    CFDictionarySetValue(query, kSecAttrService, CFSTR("org.kde.kdeconnect.rakshak"));
    CFDictionarySetValue(query, kSecAttrAccount, account);
    CFRelease(account);
    return query;
}
}

RakshakKeychain::ReadResult RakshakKeychain::read(const QString &profilePath, QByteArray &key)
{
    auto query = keyQuery(profilePath);
    CFDictionarySetValue(query, kSecReturnData, kCFBooleanTrue);
    CFTypeRef result = nullptr;
    const auto status = SecItemCopyMatching(query, &result);
    CFRelease(query);
    if (status == errSecItemNotFound) {
        return ReadResult::Missing;
    }
    if (status != errSecSuccess || !result || CFGetTypeID(result) != CFDataGetTypeID()) {
        if (result) {
            CFRelease(result);
        }
        return ReadResult::Unavailable;
    }
    auto data = static_cast<CFDataRef>(result);
    key = QByteArray(reinterpret_cast<const char *>(CFDataGetBytePtr(data)), CFDataGetLength(data));
    CFRelease(result);
    return ReadResult::Found;
}

bool RakshakKeychain::store(const QString &profilePath, const QByteArray &key)
{
    auto query = keyQuery(profilePath);
    const auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8 *>(key.constData()), key.size());
    CFDictionarySetValue(query, kSecValueData, data);
    const auto status = SecItemAdd(query, nullptr);
    CFRelease(data);
    CFRelease(query);
    return status == errSecSuccess;
}

bool RakshakKeychain::remove(const QString &profilePath)
{
    auto query = keyQuery(profilePath);
    const auto status = SecItemDelete(query);
    CFRelease(query);
    return status == errSecSuccess || status == errSecItemNotFound;
}
