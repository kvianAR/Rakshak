// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#include "screenplugin.h"

#include <KPluginFactory>
#include <QBuffer>
#include <QImageReader>
#include <QPointer>
#include <QUuid>

K_PLUGIN_CLASS_WITH_JSON(ScreenPlugin, "kdeconnect_rakshakscreen.json")

namespace
{
const auto screenPacket = QStringLiteral("rakshak.screen.v1");
const auto allowedKey = QStringLiteral("allowScreenRequests");
constexpr qsizetype MaxEncodedFrame = 700000;
QPointer<ScreenPlugin> activeShare;
}

ScreenPlugin::ScreenPlugin(QObject *parent, const QVariantList &args)
    : KdeConnectPlugin(parent, args)
    , m_capture(
          [this](const QByteArray &jpeg) {
              sendFrame(jpeg);
          },
          [this] {
              finish(true, QStringLiteral("capture-error"));
          })
{
    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout, this, &ScreenPlugin::checkSession);
    connect(device(), &Device::reachableChanged, this, [this] {
        if (!device()->isReachable()) {
            finish(false, QStringLiteral("disconnected"));
        }
    });
    connect(config(), &KdeConnectPluginConfig::configChanged, this, [this] {
        if (!sharingAllowed() && (m_state == State::Sharing || m_state == State::Pending)) {
            finish(true, QStringLiteral("denied"));
        }
        Q_EMIT sharingAllowedChanged(sharingAllowed());
    });
}

ScreenPlugin::~ScreenPlugin()
{
    finish(false);
}

QString ScreenPlugin::dbusPath() const
{
    return QStringLiteral("/modules/kdeconnect/devices/%1/rakshakscreen").arg(device()->id());
}

QString ScreenPlugin::sessionState() const
{
    return m_message;
}

bool ScreenPlugin::sharingAllowed() const
{
    return config()->getBool(allowedKey, false);
}

QStringList ScreenPlugin::displays() const
{
    return RakshakCapture::displayNames();
}

void ScreenPlugin::setSharingAllowed(bool allowed)
{
    config()->set(allowedKey, allowed);
}

void ScreenPlugin::setState(State state, const QString &message)
{
    m_state = state;
    const_cast<Device *>(device())->setScreenSharingActive(state == State::Sharing);
    m_message = message.isEmpty() ? QStringLiteral("idle") : message;
    Q_EMIT sessionStateChanged(m_message);
}

void ScreenPlugin::request()
{
    if (m_state != State::Idle || !device()->isReachable() || !device()->isPaired()) {
        return;
    }
    m_session = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_sessionAge.start();
    setState(State::Requested, QStringLiteral("requested"));
    if (send(QStringLiteral("request"))) {
        m_timer.start();
    } else {
        finish(false, QStringLiteral("disconnected"));
    }
}

void ScreenPlugin::allow(int display, int height, int fps)
{
    if (m_state != State::Pending || !sharingAllowed() || !device()->isReachable() || !device()->isPaired() || activeShare) {
        return;
    }
    if (!RakshakCapture::permission()) {
        RakshakCapture::requestPermission();
        finish(true, QStringLiteral("permission"));
        return;
    }
    if (display < 0 || display >= displays().size() || (height != 480 && height != 720 && height != 1080) || (fps != 15 && fps != 30)) {
        return;
    }
    activeShare = this;
    m_peerHeartbeat.start();
    m_sessionAge.restart();
    setState(State::Sharing, QStringLiteral("sharing"));
    if (!send(QStringLiteral("accepted"))) {
        finish(false, QStringLiteral("disconnected"));
        return;
    }
    m_capture.start(display, height, fps);
}

void ScreenPlugin::stop()
{
    finish(true);
}

void ScreenPlugin::finish(bool sendStop, const QString &message)
{
    if (m_state == State::Sharing) {
        m_capture.stop();
    }
    if (activeShare == this) {
        activeShare.clear();
    }
    if (sendStop && m_state != State::Idle) {
        send(QStringLiteral("stop"));
    }
    m_session.clear();
    m_timer.stop();
    setState(State::Idle, message);
}

bool ScreenPlugin::send(const QString &action, const QString &jpeg)
{
    if (m_session.isEmpty() || !device()->isPaired() || !device()->isReachable()) {
        return false;
    }
    NetworkPacket packet(screenPacket, {{QStringLiteral("action"), action}, {QStringLiteral("session"), m_session}});
    if (!jpeg.isEmpty()) {
        packet.set(QStringLiteral("jpeg"), jpeg);
    }
    return sendPacket(packet);
}

void ScreenPlugin::sendFrame(const QByteArray &jpeg)
{
    if (m_state == State::Sharing && sharingAllowed()) {
        send(QStringLiteral("frame"), QString::fromLatin1(jpeg.toBase64()));
    }
}

void ScreenPlugin::receiveFrame(const QString &jpeg)
{
    if (jpeg.isEmpty() || jpeg.size() > MaxEncodedFrame || (m_lastFrame.isValid() && m_lastFrame.elapsed() < 20)) {
        return;
    }
    m_lastFrame.start();
    QByteArray bytes = QByteArray::fromBase64(jpeg.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "jpeg");
    const auto size = reader.size();
    if (size.isValid() && size.width() <= 1920 && size.height() <= 1080) {
        Q_EMIT frameReceived(jpeg);
    }
}

void ScreenPlugin::receivePacket(const NetworkPacket &packet)
{
    const auto action = packet.get<QString>(QStringLiteral("action"));
    const auto id = packet.get<QString>(QStringLiteral("session"));
    if (id.size() != 36 || QUuid(id).isNull()) {
        return;
    }
    if (action == QStringLiteral("request")) {
        if (m_lastRequest.isValid() && m_lastRequest.elapsed() < 5000) {
            return;
        }
        m_lastRequest.start();
        if (m_state != State::Idle || !sharingAllowed() || activeShare) {
            return;
        }
        m_session = id;
        m_sessionAge.start();
        setState(State::Pending, QStringLiteral("pending"));
        m_timer.start();
        return;
    }
    if (id != m_session) {
        return;
    }
    if (action == QStringLiteral("stop")) {
        finish(false, QStringLiteral("ended"));
    } else if (action == QStringLiteral("accepted") && m_state == State::Requested) {
        m_sessionAge.restart();
        setState(State::Viewing, QStringLiteral("viewing"));
        send(QStringLiteral("heartbeat"));
    } else if (action == QStringLiteral("heartbeat") && m_state == State::Sharing) {
        m_peerHeartbeat.restart();
    } else if (action == QStringLiteral("frame") && m_state == State::Viewing) {
        receiveFrame(packet.get<QString>(QStringLiteral("jpeg")));
    }
}

void ScreenPlugin::checkSession()
{
    if (m_state == State::Pending || m_state == State::Requested) {
        if (m_sessionAge.elapsed() >= 60000) {
            finish(true, QStringLiteral("expired"));
        }
        return;
    }
    if (m_sessionAge.elapsed() >= 30 * 60 * 1000) {
        finish(true, QStringLiteral("expired"));
    } else if (m_state == State::Viewing) {
        send(QStringLiteral("heartbeat"));
    } else if (m_state == State::Sharing) {
        if (!RakshakCapture::permission()) {
            finish(true, QStringLiteral("permission"));
        } else if (m_peerHeartbeat.elapsed() > 10000) {
            finish(true, QStringLiteral("disconnected"));
        }
    }
}

#include "moc_screenplugin.cpp"
#include "screenplugin.moc"
