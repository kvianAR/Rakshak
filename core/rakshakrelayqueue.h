// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QByteArray>
#include <QString>

namespace RakshakRelayQueue
{
// One bounded, expiring item. The pairing secret is held in Keychain.
bool save(const QString &path, const QByteArray &secret, const QString &text);
QString read(const QString &path, const QByteArray &secret);
}
