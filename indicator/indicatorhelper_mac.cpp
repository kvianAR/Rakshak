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
#include <algorithm>

#include "serviceregister_mac.h"
#include <dbushelper.h>
#include <kdeconnectconfig.h>

IndicatorHelper::IndicatorHelper()
{
    registerServices();
    m_restartTimer.setSingleShot(true);
    QObject::connect(&m_restartTimer, &QTimer::timeout, &kdeconnectd, [this] {
        if (!m_shuttingDown && kdeconnectd.state() == QProcess::NotRunning) {
            kdeconnectd.start();
        }
    });
    QObject::connect(&kdeconnectd, &QProcess::started, &m_restartTimer, [this] {
        m_daemonUptime.start();
    });
    QObject::connect(&kdeconnectd, &QProcess::finished, &m_restartTimer, [this] {
        scheduleDaemonRestart();
    });
    QObject::connect(&kdeconnectd, &QProcess::errorOccurred, &m_restartTimer, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            scheduleDaemonRestart();
        }
    });
}

void IndicatorHelper::scheduleDaemonRestart()
{
    if (m_shuttingDown || m_restartTimer.isActive()) {
        return;
    }
    if (m_daemonUptime.isValid() && m_daemonUptime.elapsed() >= 30'000) {
        m_restartDelay = 1000;
    }
    m_daemonUptime.invalidate();
    m_restartTimer.start(m_restartDelay);
    m_restartDelay = std::min(m_restartDelay * 2, 30'000);
}

IndicatorHelper::~IndicatorHelper()
{
    stopDaemon();
}

void IndicatorHelper::stopDaemon()
{
    m_shuttingDown = true;
    m_restartTimer.stop();
    if (kdeconnectd.state() != QProcess::NotRunning) {
        kdeconnectd.closeWriteChannel();
        if (!kdeconnectd.waitForFinished(3000)) {
            kdeconnectd.terminate();
            if (!kdeconnectd.waitForFinished(1000)) {
                kdeconnectd.kill();
                kdeconnectd.waitForFinished(1000);
            }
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
    kdeconnectd.setArguments({QStringLiteral("--managed-background")});
    kdeconnectd.setProcessChannelMode(QProcess::ForwardedChannels);
    kdeconnectd.start();
    return 0;
}

void IndicatorHelper::systrayIconHook(QSystemTrayIcon &systray)
{
    QIcon icon(QStringLiteral(":/rakshak/RakshakTemplate.png"));
    icon.setIsMask(true); // Make icon adapt to menu bar color
    systray.setIcon(icon);
}
