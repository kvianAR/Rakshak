// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QByteArray>
#include <QString>

namespace RakshakKeychain
{
enum class ReadResult {
    Found,
    Missing,
    Unavailable
};
ReadResult read(const QString &profilePath, QByteArray &key);
bool store(const QString &profilePath, const QByteArray &key);
bool remove(const QString &profilePath);
}
