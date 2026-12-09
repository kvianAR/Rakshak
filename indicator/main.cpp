/*
 * SPDX-FileCopyrightText: 2016 Aleix Pol Gonzalez <aleixpol@kde.org>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include <QApplication>
#include <QIcon>
#include <QPointer>
#include <QProcess>
#include <QQuickStyle>
#include <QThread>

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
#include <QSystemTrayIcon>
#else
#include <KStatusNotifierItem>
#endif

#include <KAboutData>
#include <KColorSchemeManager>
#include <KCrash>
#include <KDBusService>
#include <KLocalizedString>

#include "core/productbranding.h"
#include "dbusinterfaces/dbusinterfaces.h"
#include "deviceindicator.h"
#include "kdeconnect-version.h"
#include "models/devicesmodel.h"
#include "models/devicessortproxymodel.h"

#include <QSignalBlocker>
#include <dbushelper.h>
#include <dbushelpers.h>
#ifdef Q_OS_MACOS
#include "dbusinterfaces/rakshakbackgrounddbus.h"
#include "serviceregister_mac.h"
#include <QDBusServiceWatcher>
#include <QMessageBox>
#include <QLockFile>
#include <QDir>
#include <QStandardPaths>
#endif

#include "indicatorhelper.h"
#include "openconfig.h"

#ifdef Q_OS_MACOS
class BackgroundControls : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kdeconnect.RakshakBackground")
    Q_PROPERTY(bool menuBarIconVisible READ menuBarIconVisible SCRIPTABLE true)
    Q_PROPERTY(QString recoveryStatus READ recoveryStatus SCRIPTABLE true)

public:
    explicit BackgroundControls(QSystemTrayIcon &icon, bool managed)
        : m_icon(icon)
        , m_managed(managed)
    {
    }

    bool menuBarIconVisible() const
    {
        return m_icon.isVisible();
    }

    QString recoveryStatus() const
    {
        const auto status = rakshakRecoveryStatus();
        return status == QStringLiteral("enabled") && m_managed ? QStringLiteral("active") : status;
    }

    static void closeWindow()
    {
        const auto message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.kdeconnect.app"),
                                                            QStringLiteral("/MainApplication"),
                                                            QStringLiteral("org.qtproject.Qt.QCoreApplication"),
                                                            QStringLiteral("quit"));
        QDBusConnection::sessionBus().asyncCall(message);
    }

public Q_SLOTS:
    Q_SCRIPTABLE void setMenuBarIconVisible(bool visible)
    {
        m_icon.setVisible(visible);
    }

    Q_SCRIPTABLE QString setRecoveryEnabled(bool enabled)
    {
        if (rakshakSetRecoveryEnabled(enabled) || recoveryStatus() == QStringLiteral("approval")) {
            return recoveryStatus();
        }
        return QStringLiteral("error");
    }

    Q_SCRIPTABLE void stop()
    {
        closeWindow();
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
    }

private:
    QSystemTrayIcon &m_icon;
    bool m_managed;
};
#endif

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    // If ran from a console, redirect the output there
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        freopen("CONOUT$", "w", stdout);
        freopen("CONOUT$", "w", stderr);
    }
#endif

    QApplication app(argc, argv);

#ifdef Q_OS_MACOS
    const bool recoveryAgent = app.arguments().contains(QStringLiteral("--rakshak-recovery"));
    const auto runtimeDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (!QDir().mkpath(runtimeDir)) {
        return 1;
    }
    QLockFile sessionLock(QDir(runtimeDir).filePath(QStringLiteral("rakshak-session.lock")));
    sessionLock.setStaleLockTime(0);
    if (!sessionLock.tryLock(recoveryAgent ? 4000 : 0)) {
        if (!recoveryAgent) {
            OpenConfig config;
            config.openConfiguration();
        }
        return 0;
    }
    if (!recoveryAgent && rakshakRecoveryStatus() == QStringLiteral("enabled") && rakshakStartRecoveryAgent()) {
        sessionLock.unlock();
        return 0;
    }
#endif

    IndicatorHelper helper;
    const int daemonStatus = helper.startDaemon();
    if (daemonStatus != 0) {
        return daemonStatus;
    }

#if defined(Q_OS_MAC)
    const auto productName = QStringLiteral("Rakshak");
    const auto productVersion = QStringLiteral(RAKSHAK_DISPLAY_VERSION);
#else
    const auto productName = i18n("KDE Connect");
    const auto productVersion = QStringLiteral(KDECONNECT_VERSION_STRING);
#endif
    KAboutData aboutData(QStringLiteral("kdeconnect-indicator"),
                         productName,
                         productVersion,
                         i18n("%1 menu bar controls", productName),
                         KAboutLicense::GPL,
                         i18n("© 2016–2025 KDE Connect Team"));
    aboutData.addAuthor(i18n("Aleix Pol Gonzalez"), {}, QStringLiteral("aleixpol@kde.org"));
    aboutData.addAuthor(i18n("Albert Vaca Cintora"), {}, QStringLiteral("albertvaka@kde.org"));
    aboutData.setProgramLogo(desktopProductIcon());
    KAboutData::setApplicationData(aboutData);

#if defined(Q_OS_WIN) || defined(Q_OS_MAC)
    // Ensure we have a suitable color theme set for light/dark mode. KColorSchemeManager implicitly applies
    // a suitable default theme.
    KColorSchemeManager::instance();
    // Force breeze style to ensure coloring works consistently in dark mode. Specifically tab colors have
    // troubles on windows.
    QApplication::setStyle(QStringLiteral("breeze"));
    // Force breeze icon theme to ensure we can correctly adapt icons to color changes WRT dark/light mode.
    // Without this we may end up with hicolor and fail to support icon recoloring.
    QIcon::setThemeName(QStringLiteral("breeze"));
#else
    QIcon::setFallbackThemeName(QStringLiteral("breeze"));
#endif

    // Default to org.kde.desktop style unless the user forces another style
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        QQuickStyle::setStyle(QStringLiteral("org.kde.desktop"));
    }

    KCrash::initialize();

    KDBusService dbusService(KDBusService::Unique);

    DevicesModel model;
    model.setDisplayFilter(DevicesModel::Reachable | DevicesModel::Paired);
    DevicesSortProxyModel proxyModel;
    proxyModel.setSourceModel(&model);
    QMenu *menu = new QMenu;

    DaemonDbusInterface iface;

    auto refreshMenu = [&iface, &proxyModel, &menu, &productName]() {
        menu->clear();
        // Note: This is needed on macOS since a single click on the icon doesn't open the app like on other platforms.
        menu->addAction(i18n("Open %1", productName), menu, []() {
            OpenConfig oc;
            oc.openConfiguration();
        });
#ifdef Q_OS_MACOS
        auto *clipboard = menu->addAction(i18n("Clipboard synchronization"));
        clipboard->setCheckable(true);
        clipboard->setEnabled(false);
        QObject::connect(clipboard, &QAction::toggled, &iface, [&iface](bool checked) {
            iface.setClipboardEnabled(checked);
        });
        const auto updateClipboard = [clipboard](bool checked) {
            const QSignalBlocker blocker(clipboard);
            clipboard->setChecked(checked);
        };
        QObject::connect(&iface, &DaemonDbusInterface::clipboardEnabledChanged, clipboard, updateClipboard);
        setWhenAvailable(
            iface.clipboardEnabled(),
            [clipboard, updateClipboard](bool error, bool enabled) {
                clipboard->setEnabled(!error);
                updateClipboard(enabled);
            },
            clipboard);

        if (rakshakLoginItemAvailable()) {
            auto *login = menu->addAction(i18n("Launch at Login"));
            login->setCheckable(true);
            login->setChecked(rakshakLoginItemEnabled());
            QObject::connect(login, &QAction::triggered, login, [login](bool checked) {
                if (!rakshakSetLoginItemEnabled(checked)) {
                    QMessageBox::information(nullptr, i18n("Rakshak"), i18n("Review Rakshak in System Settings → General → Login Items."));
                }
                login->setChecked(rakshakLoginItemEnabled());
            });
        }
        menu->addSeparator();
#endif
        for (int i = 0, count = proxyModel.rowCount(); i < count; ++i) {
            QObject *deviceObject = proxyModel.data(proxyModel.index(i, 0), DevicesModel::DeviceRole).value<QObject *>();
            DeviceDbusInterface *device = qobject_cast<DeviceDbusInterface *>(deviceObject);
            if (device == nullptr)
                continue;

            auto indicator = new DeviceIndicator(device);
            QObject::connect(device, &DeviceDbusInterface::destroyed, indicator, &QObject::deleteLater);

            menu->addMenu(indicator);
        }
        const QStringList requests = iface.pairingRequests();
        if (!requests.isEmpty()) {
            menu->addSection(i18n("Pairing requests"));

            for (const auto &req : requests) {
                DeviceDbusInterface *dev = new DeviceDbusInterface(req, menu);
                auto pairMenu = menu->addMenu(dev->name());
                pairMenu->addAction(i18nc("Accept a pairing request", "Pair"), dev, &DeviceDbusInterface::acceptPairing);
                pairMenu->addAction(i18n("Reject"), dev, &DeviceDbusInterface::cancelPairing);
            }
        }
        // On macOS only the explicit stop action ends background sync.
#if defined(Q_OS_MACOS)
        menu->addSeparator();
        menu->addAction(i18n("Quit Window"), menu, &BackgroundControls::closeWindow);
#elif defined(Q_OS_WIN)
        menu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), i18n("Quit"), qApp, &QApplication::quit);
#endif
    };

    QObject::connect(&iface, &DaemonDbusInterface::pairingRequestsChanged, &model, refreshMenu);
    QObject::connect(&model, &DevicesModel::rowsInserted, &model, refreshMenu);
    QObject::connect(&model, &DevicesModel::rowsRemoved, &model, refreshMenu);

    // Run icon to add icon path (if necessary)
    helper.iconPathHook();

#ifdef Q_OS_MACOS
    QSystemTrayIcon systray;
    helper.systrayIconHook(systray);
    systray.setToolTip(productName);
    systray.setContextMenu(menu);
    systray.show();

    BackgroundControls controls(systray, recoveryAgent);
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(RakshakBackgroundDBus::path, &controls, QDBusConnection::ExportScriptableContents)
        || !bus.registerService(RakshakBackgroundDBus::service)) {
        qWarning("Could not register Rakshak background controls");
    }
    QDBusServiceWatcher watcher(QStringLiteral("org.kde.kdeconnect"), bus, QDBusServiceWatcher::WatchForOwnerChange);
    QObject::connect(&watcher, &QDBusServiceWatcher::serviceOwnerChanged, &model, refreshMenu);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [&helper] { helper.stopDaemon(); });
    QTimer::singleShot(0, &app, rakshakRegisterReopenHandler);
#elif defined(Q_OS_WIN)
    QSystemTrayIcon systray;
    helper.systrayIconHook(systray);
    systray.setVisible(true);
    systray.setToolTip(QStringLiteral("KDE Connect"));
    QObject::connect(&model, &DevicesModel::rowsChanged, &model, [&systray, &model]() {
        systray.setToolTip(i18np("%1 device connected", "%1 devices connected", model.rowCount()));
    });
    QObject::connect(&systray, &QSystemTrayIcon::activated, &systray, [](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            OpenConfig oc;
            oc.openConfiguration();
        }
    });

    systray.setContextMenu(menu);
#else
    KStatusNotifierItem systray;
    helper.systrayIconHook(systray);
    systray.setToolTip(QStringLiteral("kdeconnect"), productName, productName);
    systray.setCategory(KStatusNotifierItem::Communications);
    systray.setStatus(KStatusNotifierItem::Passive);
    systray.setStandardActionsEnabled(false);
    QObject::connect(&model, &DevicesModel::rowsChanged, &model, [&systray, &model, &productName]() {
        const auto count = model.rowCount();
#ifndef Q_OS_MACOS // On MacOS, setting status to Active disables color theme syncing of the menu icon
        systray.setStatus(count == 0 ? KStatusNotifierItem::Passive : KStatusNotifierItem::Active);
#endif
        systray.setToolTip(QStringLiteral("kdeconnect"), productName, i18np("%1 device connected", "%1 devices connected", count));
    });

    systray.setContextMenu(menu);
#endif

    refreshMenu();

    app.setQuitOnLastWindowClosed(false);

    return app.exec();
}

#ifdef Q_OS_MACOS
#include "main.moc"
#endif
