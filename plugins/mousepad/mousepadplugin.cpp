/**
 * SPDX-FileCopyrightText: 2018 Albert Vaca Cintora <albertvaka@gmail.com>
 * SPDX-FileCopyrightText: 2015 Martin Gräßlin <mgraesslin@kde.org>
 * SPDX-FileCopyrightText: 2014 Ahmed I. Khalil <ahmedibrahimkhali@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "mousepadplugin.h"
#include <KLocalizedString>
#include <KPluginFactory>
#include <QGuiApplication>
#include <QPointer>

#if defined(Q_OS_WIN)
#include "windowsremoteinput.h"
#elif defined(Q_OS_MACOS)
#include "macosremoteinput.h"
#else
#include "waylandremoteinput.h"
#if WITH_X11
#include "x11remoteinput.h"
#endif
#endif

#ifdef Q_OS_MACOS
static QPointer<MousepadPlugin> activeInput;
#endif

K_PLUGIN_CLASS_WITH_JSON(MousepadPlugin, "kdeconnect_mousepad.json")

MousepadPlugin::MousepadPlugin(QObject *parent, const QVariantList &args)
    : KdeConnectPlugin(parent, args)
    , m_impl(nullptr)
{
#if defined(Q_OS_WIN)
    m_impl = new WindowsRemoteInput(this);
#elif defined(Q_OS_MACOS)
    m_impl = new MacOSRemoteInput(this);
    const auto readFlag = [this](const QString &key) { return config()->getBool(key, false); };
    m_keyboardAllowed = readFlag(QStringLiteral("rakshakKeyboard"));
    m_mouseAllowed = readFlag(QStringLiteral("rakshakMouse"));
    m_idle.setSingleShot(true);
    m_idle.setInterval(8000);
    connect(&m_idle, &QTimer::timeout, this, &MousepadPlugin::endSession);
    m_accessibilityTimer.setInterval(2000);
    connect(&m_accessibilityTimer, &QTimer::timeout, this, [this] {
        const bool keyboardState = m_keyboardAllowed && m_impl->hasKeyboardSupport();
        if (keyboardState != m_keyboardState && device()->isReachable() && device()->isPaired()) {
            connected();
        }
    });
    if (m_keyboardAllowed) {
        m_accessibilityTimer.start();
    }
    connect(config(), &KdeConnectPluginConfig::configChanged, this, &MousepadPlugin::refreshPermissions);
    connect(device(), &Device::reachableChanged, this, [this] {
        if (!device()->isReachable()) {
            endSession();
        }
    });
#else
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland"), Qt::CaseInsensitive)) {
        m_impl = new WaylandRemoteInput(this);
    }
#if WITH_X11
    if (QGuiApplication::platformName() == QLatin1String("xcb")) {
        m_impl = new X11RemoteInput(this);
    }
#endif
#endif

    if (!m_impl) {
        qDebug() << "KDE Connect was built without" << QGuiApplication::platformName() << "support";
    }
}

MousepadPlugin::~MousepadPlugin()
{
#ifdef Q_OS_MACOS
    endSession();
#endif
    delete m_impl;
}

void MousepadPlugin::receivePacket(const NetworkPacket &np)
{
#ifdef Q_OS_MACOS
    if (!device()->isPaired() || !device()->isReachable() || (!m_keyboardAllowed && !m_mouseAllowed)) {
        return;
    }
    auto *input = static_cast<MacOSRemoteInput *>(m_impl);
    if (!input->hasKeyboardSupport()) {
        endSession();
        return;
    }
    const bool keyboard = np.has(QStringLiteral("specialKey")) || np.has(QStringLiteral("key"));
    const bool mouse = np.has(QStringLiteral("dx")) || np.has(QStringLiteral("dy")) || np.has(QStringLiteral("x")) || np.has(QStringLiteral("y"))
        || np.has(QStringLiteral("scroll")) || np.has(QStringLiteral("singleclick")) || np.has(QStringLiteral("doubleclick"))
        || np.has(QStringLiteral("middleclick")) || np.has(QStringLiteral("rightclick")) || np.has(QStringLiteral("singlehold"))
        || np.has(QStringLiteral("singlerelease"));
    if (keyboard == mouse || (keyboard && !m_keyboardAllowed) || (mouse && !m_mouseAllowed) || (activeInput && activeInput != this)) {
        return;
    }

    if (!m_budgetWindow.isValid() || m_budgetWindow.elapsed() >= 1000) {
        m_budgetWindow.start();
        m_packetCount = 0;
    }
    if (++m_packetCount > 300 && !np.get<bool>(QStringLiteral("singlerelease"))) {
        return;
    }
    if (input->handlePacket(np)) {
        activeInput = this;
        const_cast<Device *>(device())->setRemoteInputActive(true);
        m_idle.start();
    }
#else
    if (m_impl) {
        m_impl->handlePacket(np);
    }
#endif
}

void MousepadPlugin::connected()
{
    NetworkPacket np(PACKET_TYPE_MOUSEPAD_KEYBOARDSTATE);
    if (m_impl) {
        bool available = m_impl->hasKeyboardSupport();
#ifdef Q_OS_MACOS
        available = available && m_keyboardAllowed;
        m_keyboardState = available;
#endif
        np.set<bool>(QStringLiteral("state"), available);
    }
    sendPacket(np);
}

#ifdef Q_OS_MACOS
void MousepadPlugin::endSession()
{
    if (activeInput != this) {
        return;
    }
    static_cast<MacOSRemoteInput *>(m_impl)->releaseMouse();
    activeInput.clear();
    m_idle.stop();
    const_cast<Device *>(device())->setRemoteInputActive(false);
}

void MousepadPlugin::refreshPermissions()
{
    const bool keyboard = config()->getBool(QStringLiteral("rakshakKeyboard"), false);
    const bool mouse = config()->getBool(QStringLiteral("rakshakMouse"), false);
    if ((keyboard && !m_keyboardAllowed) || (mouse && !m_mouseAllowed)) {
        MacOSRemoteInput::requestAccessibility();
    }
    if ((!keyboard && m_keyboardAllowed) || (!mouse && m_mouseAllowed)) {
        endSession();
    }
    m_keyboardAllowed = keyboard;
    m_mouseAllowed = mouse;
    if (keyboard && !m_accessibilityTimer.isActive()) {
        m_accessibilityTimer.start();
    } else if (!keyboard) {
        m_accessibilityTimer.stop();
    }
    if (device()->isReachable() && device()->isPaired()) {
        connected();
    }
}
#endif

#include "moc_mousepadplugin.cpp"
#include "mousepadplugin.moc"
