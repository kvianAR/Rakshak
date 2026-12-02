/*
 * SPDX-FileCopyrightText: 2019 Weixuan XIAO <veyx.shaw@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "indicatorhelper.h"

#include <KLocalizedString>
#include <QApplication>
#include <QDebug>
#include <QFile>
#include <QIcon>
#include <QMessageBox>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>

#include "serviceregister_mac.h"
#include <dbushelper.h>
#include <kdeconnectconfig.h>

IndicatorHelper::IndicatorHelper()
{
    registerServices();
}

IndicatorHelper::~IndicatorHelper()
{
    if (kdeconnectd.state() != QProcess::NotRunning) {
        kdeconnectd.terminate();
        if (!kdeconnectd.waitForFinished(2000)) {
            kdeconnectd.kill();
            kdeconnectd.waitForFinished(2000);
        }
    }
}

void IndicatorHelper::iconPathHook()
{
    const QString iconPath = QStandardPaths::locate(QStandardPaths::AppDataLocation, QStringLiteral("kdeconnect-icons"), QStandardPaths::LocateDirectory);
    if (!iconPath.isNull()) {
        QStringList themeSearchPaths = QIcon::themeSearchPaths();
        themeSearchPaths << iconPath;
        QIcon::setThemeSearchPaths(themeSearchPaths);
    }
}

int IndicatorHelper::startDaemon()
{
    int dbusStatus = DBusHelper::startDBusDaemon();
    if (dbusStatus) {
        QMessageBox::critical(nullptr,
                              i18n("Rakshak"),
                              i18n("Cannot connect to DBus\n"
                                   "Rakshak will quit"),
                              QMessageBox::Abort,
                              QMessageBox::Abort);
        return dbusStatus;
    }

    // Start kdeconnectd, the daemon will not duplicate when there is already one
    QString daemonPath = QCoreApplication::applicationDirPath() + QLatin1String("/kdeconnectd");
    if (!QFile::exists(daemonPath)) {
        QMessageBox::critical(nullptr, i18n("Rakshak"), i18n("Cannot find kdeconnectd"), QMessageBox::Abort, QMessageBox::Abort);
        return -10;
    }
    kdeconnectd.setProgram(daemonPath);
    kdeconnectd.setProcessChannelMode(QProcess::ForwardedChannels);
    kdeconnectd.start();
    if (!kdeconnectd.waitForStarted(2000)) {
        QMessageBox::critical(nullptr, i18n("Rakshak"), i18n("Could not start the Rakshak communication service."));
        return -11;
    }
    return 0;
}

void IndicatorHelper::systrayIconHook(KStatusNotifierItem &systray)
{
    QIcon icon(QStringLiteral(":/rakshak/RakshakTemplate.png"));
    icon.setIsMask(true); // Make icon adapt to menu bar color
    systray.setIconByPixmap(icon);
}
