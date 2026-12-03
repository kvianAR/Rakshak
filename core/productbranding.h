// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QIcon>
#include <QString>

inline QString desktopProductName()
{
#ifdef Q_OS_MACOS
    return QStringLiteral("Rakshak");
#else
    return QStringLiteral("KDE Connect");
#endif
}

inline QIcon desktopProductIcon()
{
#ifdef Q_OS_MACOS
    return QIcon(QStringLiteral(":/rakshak/Rakshak.png"));
#else
    return QIcon::fromTheme(QStringLiteral("kdeconnect"));
#endif
}
