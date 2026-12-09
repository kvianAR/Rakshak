/*
 * SPDX-FileCopyrightText: 2019 Weixuan XIAO <veyx.shaw@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#ifndef INDICATORHELPER_H
#define INDICATORHELPER_H

#include <QtGlobal>

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
#include <QSystemTrayIcon>
#else
#include <KStatusNotifierItem>
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
#include <QProcess>
#endif

#ifdef Q_OS_MACOS
#include <QElapsedTimer>
#include <QTimer>
#endif

#ifdef Q_OS_WIN
#include <QUrl>
namespace processes
{
const QString dbus_daemon = QStringLiteral("dbus-daemon.exe");
const QString kdeconnect_daemon = QStringLiteral("kdeconnectd.exe");
const QString kdeconnect_app = QStringLiteral("kdeconnect-app.exe");
const QString kdeconnect_handler = QStringLiteral("kdeconnect-handler.exe");
const QString kdeconnect_sms = QStringLiteral("kdeconnect-sms.exe");
};
#endif

class IndicatorHelper
{
public:
    IndicatorHelper();
    ~IndicatorHelper();

    void iconPathHook();

    int startDaemon();

#ifdef Q_OS_MACOS
    void stopDaemon();
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    void systrayIconHook(QSystemTrayIcon &systray);
#else
    void systrayIconHook(KStatusNotifierItem &systray);
#endif

private:
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    QProcess kdeconnectd;
#endif

#ifdef Q_OS_MACOS
    void scheduleDaemonRestart();

    QTimer m_restartTimer;
    QElapsedTimer m_daemonUptime;
    int m_restartDelay = 1000;
    bool m_shuttingDown = false;
#endif

#ifdef Q_OS_WIN
    /**
     * Terminate processes of KDE Connect like kdeconnectd.exe and dbus-daemon.exe
     *
     * @return True if termination was successful, false otherwise
     */

    bool terminateProcess(const QString &processName, const QUrl &indicatorUrl) const;
    QUrl m_indicatorUrl;
#endif
};

#endif
