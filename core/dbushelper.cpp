/**
 * SPDX-FileCopyrightText: 2014 Albert Vaca <albertvaka@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "dbushelper.h"
#include "core_debug.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

#include "kdeconnectconfig.h"

#ifdef Q_OS_MAC
#include <KLocalizedString>
#include <QElapsedTimer>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <memory>
#endif

namespace DBusHelper
{

void filterNonExportableCharacters(QString &s)
{
    static QRegularExpression regexp(QStringLiteral("[^A-Za-z0-9_]"), QRegularExpression::CaseInsensitiveOption);
    s.replace(regexp, QLatin1String("_"));
}

#ifdef Q_OS_MAC

const QString DBUS_LAUNCHD_SESSION_BUS_SOCKET = QStringLiteral("DBUS_LAUNCHD_SESSION_BUS_SOCKET");

QProcess *m_dbusProcess = nullptr;
std::unique_ptr<QTemporaryDir> busDirectory;

void setLaunchctlEnv(const QString &env)
{
    QProcess setLaunchdDBusEnv;
    setLaunchdDBusEnv.setProgram(QStringLiteral("launchctl"));
    setLaunchdDBusEnv.setArguments({QStringLiteral("setenv"), DBUS_LAUNCHD_SESSION_BUS_SOCKET, env});
    setLaunchdDBusEnv.start();
    setLaunchdDBusEnv.waitForFinished();
}

void unsetLaunchctlEnv()
{
    QProcess unsetLaunchdDBusEnv;
    unsetLaunchdDBusEnv.setProgram(QStringLiteral("launchctl"));
    unsetLaunchdDBusEnv.setArguments({QStringLiteral("unsetenv"), DBUS_LAUNCHD_SESSION_BUS_SOCKET});
    unsetLaunchdDBusEnv.start();
    unsetLaunchdDBusEnv.waitForFinished();
}

void stopDBusDaemon()
{
    if (m_dbusProcess != nullptr) {
        m_dbusProcess->terminate();
        if (!m_dbusProcess->waitForFinished(2000)) {
            m_dbusProcess->kill();
            m_dbusProcess->waitForFinished(2000);
        }
        delete m_dbusProcess;
        m_dbusProcess = nullptr;
        unsetLaunchctlEnv();
        busDirectory.reset();
    }
}

int startDBusDaemon()
{
    if (m_dbusProcess) {
        return 0;
    }

    auto directory = std::make_unique<QTemporaryDir>(QStringLiteral("/tmp/rakshak-dbus-XXXXXX"));
    if (!directory->isValid()) {
        qCCritical(KDECONNECT_CORE) << "Failed to create the private D-Bus directory";
        return -1;
    }

    QString kdeconnectDBusConfiguration;
    QString dbusDaemonExecutable = QStandardPaths::findExecutable(QStringLiteral("dbus-daemon"), {QCoreApplication::applicationDirPath()});
    if (!dbusDaemonExecutable.isNull()) {
        kdeconnectDBusConfiguration = QStandardPaths::locate(QStandardPaths::AppDataLocation, QStringLiteral("dbus-1/session.conf"));
    } else {
        // macOS Debug env
        dbusDaemonExecutable = QLatin1String(qgetenv("craftRoot")) + QLatin1String("/../bin/dbus-daemon");
        kdeconnectDBusConfiguration = QLatin1String(qgetenv("craftRoot")) + QLatin1String("/../share/dbus-1/session.conf");
    }
    auto process = std::make_unique<QProcess>();
    process->setProgram(dbusDaemonExecutable);
    process->setArguments({QStringLiteral("--print-address"),
                           QStringLiteral("--nofork"),
                           QStringLiteral("--config-file"),
                           kdeconnectDBusConfiguration,
                           QStringLiteral("--address"),
                           QStringLiteral("unix:tmpdir=") + directory->path()});
    process->setWorkingDirectory(QCoreApplication::applicationDirPath());
    process->start();
    if (!process->waitForStarted(3000)) {
        qCCritical(KDECONNECT_CORE) << "Failed to start the private D-Bus daemon";
        return -2;
    }

    QElapsedTimer timeout;
    timeout.start();
    while (!process->canReadLine() && timeout.elapsed() < 3000 && process->state() != QProcess::NotRunning) {
        process->waitForReadyRead(qMax(1, 3000 - int(timeout.elapsed())));
    }
    const auto address = QString::fromUtf8(process->readLine()).trimmed();
    static const QRegularExpression pathPattern(QStringLiteral("^unix:path=([^,]+)"));
    const auto path = pathPattern.match(address).captured(1);
    if (!path.startsWith(directory->path() + QLatin1Char('/'))) {
        qCCritical(KDECONNECT_CORE) << "Private D-Bus did not return an address in its runtime directory";
        return -3;
    }

    setLaunchctlEnv(path);
    qputenv("DBUS_SESSION_BUS_ADDRESS", address.toUtf8());
    if (!QDBusConnection::sessionBus().isConnected()) {
        unsetLaunchctlEnv();
        qunsetenv("DBUS_SESSION_BUS_ADDRESS");
        qCCritical(KDECONNECT_CORE) << "Failed to connect to the private D-Bus daemon";
        return -4;
    }

    busDirectory = std::move(directory);
    m_dbusProcess = process.release();
    qAddPostRoutine(stopDBusDaemon);
    qCDebug(KDECONNECT_CORE) << "Private D-Bus daemon launched and connected.";
    return 0;
}

#endif // Q_OS_MAC

} // namespace DBusHelper
