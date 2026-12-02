/**
 * SPDX-FileCopyrightText: 2013 Albert Vaca <albertvaka@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "lanlinkprovider.h"
#ifdef Q_OS_MACOS
#include "rakshaktailnet.h"
#endif
#include "core_debug.h"

#include <memory>

#ifndef Q_OS_WIN
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#else
#include <winsock2.h>
// Winsock2 needs to be included before any other header
#include <mstcpip.h>
#endif

#include <QHostInfo>
#include <QNetworkDatagram>
#include <QMetaEnum>
#include <QNetworkInterface>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QSslCipher>
#include <QSslConfiguration>
#include <QSslKey>
#include <QStringList>
#include <QTcpServer>
#include <QUdpSocket>

#include "daemon.h"
#include "dbushelper.h"
#include "kdeconnectconfig.h"
#include "landevicelink.h"
#include "mdnshdiscovery.h"
#if !defined(Q_OS_WIN) && !defined(Q_OS_MAC)
#include "avahidiscovery.h"
#endif

// The size here is arbitrary, it needs to be considerably long as it includes the capabilities but there needs to be a limit.
// Tested between my systems and I get around 2000 per identity package.
static const int MAX_IDENTITY_PACKET_SIZE = 8192;

static const int MAX_UNPAIRED_CONNECTIONS = 42;

static const long MILLIS_DELAY_BETWEEN_CONNECTIONS_TO_SAME_DEVICE = 500;

LanLinkProvider::LanLinkProvider(bool testMode, bool isDisabled)
    : m_server(new Server(this))
#ifdef Q_OS_MACOS
    , m_tailnetServer(new Server(this))
    , m_tailnet(new RakshakTailnet(this))
#endif
    , m_udpSocket(this)
    , m_tcpPort(0)
    , m_testMode(testMode)
    , m_combineNetworkChangeTimer(this)
    , m_disabled(isDisabled)
{
#if defined(Q_OS_WIN) || defined(Q_OS_MAC)
    // TODO: Both Windows and macOS have system APIs for mDNS that we could use.
    //       Windows docs: https://learn.microsoft.com/en-us/uwp/api/windows.networking.servicediscovery.dnssd
    m_mdnsDiscovery = new MdnshDiscovery(this);
#else
    if (AvahiDiscovery::hasAvahiDaemonRunning()) {
        qCDebug(KDECONNECT_CORE) << "Using Avahi for mDNS discovery";
        m_mdnsDiscovery = new AvahiDiscovery(this);
    } else {
        qCDebug(KDECONNECT_CORE) << "Using mdnsh for mDNS discovery";
        m_mdnsDiscovery = new MdnshDiscovery(this);
    }
#endif

    m_combineNetworkChangeTimer.setInterval(0); // increase this if waiting a single event-loop iteration is not enough
    m_combineNetworkChangeTimer.setSingleShot(true);
    connect(&m_combineNetworkChangeTimer, &QTimer::timeout, this, &LanLinkProvider::debouncedOnNetworkChange);

#ifdef Q_OS_MAC
    connect(m_tailnet, &RakshakTailnet::statusChanged, this, [this] {
        Q_EMIT tailnetStatusChanged();
        if (m_tailnet->online()) {
            onNetworkChange();
        } else {
            for (auto *link : std::as_const(m_links)) {
                if (link->usesEmbeddedTailnet()) {
                    link->disconnectLink();
                }
            }
        }
    });
    connect(m_tailnet, &RakshakTailnet::datagram, this, [this](const QHostAddress &peer, const QByteArray &data) {
        processIdentityDatagram(peer, data, true);
    });
    connect(m_tailnetServer, &QTcpServer::newConnection, this, [this] {
        while (m_tailnetServer->hasPendingConnections()) {
            auto *socket = m_tailnetServer->nextPendingConnection();
            if (!socket) {
                continue;
            }
            socket->setReadBufferSize(64 * 1024);
            connect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);
            auto *timer = new QTimer(socket);
            timer->setSingleShot(true);
            connect(timer, &QTimer::timeout, socket, &QSslSocket::abort);
            timer->start(2000);
            const auto receivePreamble = [this, socket, timer] {
                if (!socket->canReadLine()) {
                    if (socket->bytesAvailable() >= 128) {
                        socket->abort();
                    }
                    return;
                }
                QHostAddress address;
                if (!m_tailnet->authenticate(socket->readLine(129), address) || !acceptsPeer(address)) {
                    socket->abort();
                    return;
                }
                disconnect(socket, &QSslSocket::readyRead, this, nullptr);
                timer->stop();
                timer->deleteLater();
                socket->setReadBufferSize(0);
                socket->setProperty("rakshakOverlayPeer", address.toString());
                acceptIdentitySocket(socket);
            };
            connect(socket, &QSslSocket::readyRead, this, receivePreamble);
            receivePreamble();
        }
    });
    m_reconnectTimer.setInterval(20000);
    connect(&m_reconnectTimer, &QTimer::timeout, this, [this] {
        const auto &config = KdeConnectConfig::instance();
        if (config.customDevices().isEmpty()) {
            return;
        }
        for (const auto &deviceId : KdeConnectConfig::instance().trustedDevices()) {
            if (m_pausedDevices.contains(deviceId)
                || KdeConnectConfig::instance().getDeviceProperty(deviceId, QStringLiteral("rakshakAutomaticRetry")) == QStringLiteral("false")) {
                continue;
            }
            const auto *link = m_links.value(deviceId);
            if (!link || !link->isConnected()) {
                onNetworkChange();
                return;
            }
        }
    });
#endif
    connect(&m_udpSocket, &QIODevice::readyRead, this, &LanLinkProvider::udpBroadcastReceived);

    m_server->setProxy(QNetworkProxy::NoProxy);
    connect(m_server, &QTcpServer::newConnection, this, &LanLinkProvider::newTcpConnection);

    m_udpSocket.setProxy(QNetworkProxy::NoProxy);

    connect(&m_udpSocket, &QAbstractSocket::errorOccurred, this, [](QAbstractSocket::SocketError socketError) {
        qWarning() << "Error sending UDP packet:" << socketError;
    });

    const auto checkNetworkChange = [this]() {
        onNetworkChange();
    };
    // Detect when a network interface changes status, so we announce ourselves in the new network
    QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::Reachability);

    // We want to know if our current network reachability has changed, or if we change from one network to another
    if (auto *information = QNetworkInformation::instance()) {
        connect(information, &QNetworkInformation::reachabilityChanged, this, checkNetworkChange);
        connect(information, &QNetworkInformation::transportMediumChanged, this, checkNetworkChange);
    }
}

LanLinkProvider::~LanLinkProvider()
{
#ifdef Q_OS_MACOS
    m_tailnet->disconnect(this);
    m_tailnet->stop();
#endif
    delete m_mdnsDiscovery;
}

void LanLinkProvider::enable()
{
    if (m_disabled == true) {
        m_disabled = false;
        onStart();
    }
}

void LanLinkProvider::disable()
{
    if (m_disabled == false) {
        onStop();
        m_disabled = true;
    }
}

void LanLinkProvider::onStart()
{
    if (m_disabled) {
        return;
    }

    const QHostAddress bindAddress = m_testMode ? QHostAddress::LocalHost : QHostAddress::Any;

    bool success = m_udpSocket.bind(bindAddress, UDP_PORT, QUdpSocket::ShareAddress);
    if (!success) {
        QAbstractSocket::SocketError sockErr = m_udpSocket.error();
        // Refer to https://doc.qt.io/qt-5/qabstractsocket.html#SocketError-enum to decode socket error number
        QString errorMessage = QString::fromLatin1(QMetaEnum::fromType<QAbstractSocket::SocketError>().valueToKey(sockErr));
        qCritical(KDECONNECT_CORE) << "Failed to bind UDP socket on port" << UDP_PORT << "with error" << errorMessage;
    }
    if (!success) {
        return;
    }

    m_tcpPort = MIN_TCP_PORT;
    while (!m_server->listen(bindAddress, m_tcpPort)) {
        m_tcpPort++;
        if (m_tcpPort > MAX_TCP_PORT) { // No ports available?
            qCritical(KDECONNECT_CORE) << "Error opening a port in range" << MIN_TCP_PORT << "-" << MAX_TCP_PORT;
            m_tcpPort = 0;
            m_udpSocket.close();
            return;
        }
    }

    updateDiscoveryMode();
    updateEmbeddedTailnet();
    broadcastUdpIdentityPacket();
#ifdef Q_OS_MAC
    m_reconnectTimer.start();
#endif

    qCDebug(KDECONNECT_CORE) << "LanLinkProvider started";
}

void LanLinkProvider::onStop()
{
    if (m_disabled) {
        return;
    }
    m_reconnectTimer.stop();
    m_combineNetworkChangeTimer.stop();
#ifdef Q_OS_MACOS
    m_tailnet->stop();
    m_tailnetServer->close();
#endif
    if (m_mdnsActive) {
        m_mdnsDiscovery->onStop();
        m_mdnsActive = false;
    }
    m_udpSocket.close();
    m_server->close();
    for (auto *link : std::as_const(m_links)) {
        link->disconnectLink();
    }
    qCDebug(KDECONNECT_CORE) << "LanLinkProvider stopped";
}

void LanLinkProvider::onNetworkChange()
{
    if (m_disabled) {
        return;
    }
    if (m_combineNetworkChangeTimer.isActive()) {
        qCDebug(KDECONNECT_CORE) << "Device discovery triggered too fast, ignoring";
        return;
    }
    m_combineNetworkChangeTimer.start();
}

// I'm in a new network, let's be polite and introduce myself
void LanLinkProvider::debouncedOnNetworkChange()
{
    if (m_disabled) {
        return;
    }
    if (!m_server->isListening()) {
        qWarning() << "TCP server not listening, not broadcasting";
        return;
    }

    Q_ASSERT(m_tcpPort != 0);

#ifdef Q_OS_MACOS
    for (auto *link : std::as_const(m_links)) {
        if (!acceptsPeer(link->hostAddress())) {
            link->disconnectLink();
        }
    }
#endif
    broadcastUdpIdentityPacket();
    if (m_mdnsActive) {
        m_mdnsDiscovery->onNetworkChange();
    }
}

bool LanLinkProvider::isPrivateOverlay(const QHostAddress &address)
{
    bool mapped = false;
    const QHostAddress ipv4(address.toIPv4Address(&mapped));
    return mapped ? ipv4.isInSubnet(QHostAddress(QStringLiteral("100.64.0.0")), 10)
                  : address.isInSubnet(QHostAddress(QStringLiteral("fd7a:115c:a1e0::")), 48);
}

bool LanLinkProvider::acceptsPeer(const QHostAddress &address) const
{
#ifdef Q_OS_MAC
    if (!m_testMode) {
        const auto mode = KdeConnectConfig::instance().networkMode();
        if (isPrivateOverlay(address)) {
            return mode != QStringLiteral("lan");
        }
        if (mode == QStringLiteral("private")) {
            return false;
        }
        bool mapped = false;
        const quint32 ip = address.toIPv4Address(&mapped);
        const auto peer = mapped ? QHostAddress(ip) : address;
        for (const auto &iface : QNetworkInterface::allInterfaces()) {
            if (!(iface.flags() & QNetworkInterface::IsUp) || (iface.flags() & QNetworkInterface::IsLoopBack)) {
                continue;
            }
            for (const auto &entry : iface.addressEntries()) {
                if (entry.prefixLength() > 0 && peer.isInSubnet(entry.ip(), entry.prefixLength())) {
                    return true;
                }
            }
        }
        return false;
    }
#endif
    return !address.isNull();
}

void LanLinkProvider::updateDiscoveryMode()
{
    bool enableMdns = true;
#ifdef Q_OS_MAC
    enableMdns = m_testMode || KdeConnectConfig::instance().networkMode() != QStringLiteral("private");
#endif
    if (enableMdns == m_mdnsActive) {
        return;
    }
    m_mdnsActive = enableMdns;
    if (m_mdnsActive) {
        m_mdnsDiscovery->onStart();
    } else {
        m_mdnsDiscovery->onStop();
    }
}

void LanLinkProvider::refreshNetworkMode()
{
    if (m_disabled || !m_server->isListening()) {
        return;
    }
    updateDiscoveryMode();
    updateEmbeddedTailnet();
    for (auto *link : std::as_const(m_links)) {
        if (!acceptsPeer(link->hostAddress())) {
            link->disconnectLink();
        }
    }
    onNetworkChange();
}

void LanLinkProvider::setPausedByUser(const QString &id, bool paused)
{
    if (!paused) {
        m_pausedDevices.remove(id);
        onNetworkChange();
        return;
    }
    m_pausedDevices.insert(id);
    if (auto *link = m_links.value(id)) {
        link->disconnectLink();
    }
}

QString LanLinkProvider::tailnetStatus() const
{
#ifdef Q_OS_MACOS
    return m_tailnet->snapshot();
#else
    return QStringLiteral("{}");
#endif
}

void LanLinkProvider::tailnetAction(const QString &action)
{
#ifdef Q_OS_MACOS
    if (action == QStringLiteral("connect")) {
        KdeConnectConfig::instance().setEmbeddedTailnetEnabled(true);
        updateEmbeddedTailnet();
    } else if (action == QStringLiteral("disconnect")) {
        KdeConnectConfig::instance().setEmbeddedTailnetEnabled(false);
        updateEmbeddedTailnet();
    } else if (action == QStringLiteral("logout")) {
        KdeConnectConfig::instance().setEmbeddedTailnetEnabled(false);
        m_tailnet->action(action);
    } else if (action == QStringLiteral("login")) {
        m_tailnet->action(action);
    }
#else
    Q_UNUSED(action);
#endif
}

void LanLinkProvider::updateEmbeddedTailnet()
{
#ifdef Q_OS_MACOS
    const auto &config = KdeConnectConfig::instance();
    if (m_disabled || !config.embeddedTailnetEnabled() || config.networkMode() == QStringLiteral("lan")) {
        m_tailnet->stop();
        m_tailnetServer->close();
        return;
    }
    if (!m_tailnetServer->isListening() && !m_tailnetServer->listen(QHostAddress::LocalHost)) {
        qCWarning(KDECONNECT_CORE) << "Could not start Rakshak's local private network listener";
        return;
    }
    m_tailnet->start(m_tailnetServer->serverPort());
#endif
}

QHostAddress LanLinkProvider::peerAddress(const QSslSocket *socket)
{
    const QHostAddress logicalPeer(socket->property("rakshakOverlayPeer").toString());
    return logicalPeer.isNull() ? socket->peerAddress() : logicalPeer;
}

bool LanLinkProvider::usesEmbeddedTailnet(const QSslSocket *socket)
{
    return socket->property("rakshakOverlayPeer").isValid();
}

bool LanLinkProvider::configureTailnetSocket(QSslSocket *socket, const QHostAddress &target) const
{
#ifdef Q_OS_MACOS
    if (m_tailnet->online() && isPrivateOverlay(target) && target.protocol() == QAbstractSocket::IPv4Protocol) {
        socket->setProxy(m_tailnet->proxy());
        socket->setProperty("rakshakOverlayPeer", target.toString());
        return true;
    }
#else
    Q_UNUSED(socket);
    Q_UNUSED(target);
#endif
    return false;
}

bool LanLinkProvider::registerTailnetPayload(quint16 port, const QHostAddress &peer, QObject *owner, const std::function<void()> &ready)
{
#ifdef Q_OS_MACOS
    if (!m_tailnet->registerPort(port, peer)) {
        return false;
    }
    connect(m_tailnet, &RakshakTailnet::portRegistered, owner, [port, ready](quint16 registered) {
        if (port == registered) {
            ready();
        }
    });
    connect(owner, &QObject::destroyed, m_tailnet, [helper = m_tailnet, port] {
        helper->unregisterPort(port);
    });
    return true;
#else
    Q_UNUSED(port);
    Q_UNUSED(peer);
    Q_UNUSED(owner);
    Q_UNUSED(ready);
    return false;
#endif
}

void LanLinkProvider::sendTailnetIdentity(const QHostAddress &address)
{
#ifdef Q_OS_MACOS
    NetworkPacket identity = KdeConnectConfig::instance().deviceInfo().toIdentityPacket();
    identity.set(QStringLiteral("tcpPort"), UDP_PORT);
    m_tailnet->sendIdentity(address, identity.serialize());
#else
    Q_UNUSED(address);
#endif
}

void LanLinkProvider::broadcastUdpIdentityPacket()
{
    if (qEnvironmentVariableIsSet("KDECONNECT_DISABLE_UDP_BROADCAST")) {
        qWarning() << "Not broadcasting UDP because KDECONNECT_DISABLE_UDP_BROADCAST is set";
        return;
    }
    qCDebug(KDECONNECT_CORE) << "Broadcasting identity packet";

    sendUdpIdentityPacket(getBroadcastAddresses());
#ifdef Q_OS_MAC
    if (!m_testMode && KdeConnectConfig::instance().networkMode() != QStringLiteral("lan")) {
        const auto devices = KdeConnectConfig::instance().customDevices();
        static const QRegularExpression magicDns(QStringLiteral("^(?:[a-z0-9-]+[.])+ts[.]net[.]?$"), QRegularExpression::CaseInsensitiveOption);
        for (const auto &device : devices.mid(0, 32)) {
            if (!magicDns.match(device).hasMatch() || m_pendingDns.contains(device)) {
                continue;
            }
            m_pendingDns.insert(device);
            QHostInfo::lookupHost(device, this, [this, device](const QHostInfo &result) {
                m_pendingDns.remove(device);
                if (!KdeConnectConfig::instance().customDevices().contains(device)) {
                    return;
                }
                QList<QHostAddress> addresses;
                for (const auto &address : result.addresses()) {
                    if (isPrivateOverlay(address)) {
                        addresses.append(address);
                    }
                }
                sendUdpIdentityPacket(addresses);
            });
        }
    }
#endif
}

QList<QHostAddress> LanLinkProvider::getBroadcastAddresses()
{
    const QStringList customDevices = KdeConnectConfig::instance().customDevices();

    QList<QHostAddress> destinations;
    destinations.reserve(customDevices.length() + 1);

    // Default broadcast address
#ifdef Q_OS_MAC
    if (m_testMode || KdeConnectConfig::instance().networkMode() != QStringLiteral("private"))
#endif
        destinations.append(m_testMode ? QHostAddress::LocalHost : QHostAddress::Broadcast);

    // Custom device addresses
    for (auto &customDevice : customDevices) {
        QHostAddress address(customDevice);
        if (acceptsPeer(address) && !destinations.contains(address)) {
            destinations.append(address);
        }
    }

    return destinations;
}

void LanLinkProvider::sendUdpIdentityPacket(const QList<QHostAddress> &addresses)
{
    if (m_disabled || !m_server->isListening() || addresses.isEmpty()) {
        return;
    }
    QUdpSocket sendSocket;
    sendSocket.setProxy(QNetworkProxy::NoProxy);
    auto broadcasts = addresses;
#ifdef Q_OS_MAC
    broadcasts.clear();
    QUdpSocket directSocket;
    directSocket.setProxy(QNetworkProxy::NoProxy);
    for (const auto &address : addresses) {
        if (address == QHostAddress::Broadcast && KdeConnectConfig::instance().networkMode() != QStringLiteral("private")) {
            broadcasts.append(address);
        } else if (acceptsPeer(address)) {
            if (isPrivateOverlay(address) && m_tailnet->online()) {
                sendTailnetIdentity(address);
                continue;
            }
            // Let the system select the route for unicast, including external Tailscale.
            sendUdpIdentityPacket(directSocket, {address});
            directSocket.close();
        }
    }
    if (broadcasts.isEmpty()) {
        return;
    }
#endif
    // Broadcast from every local IPv4 address.
    for (const QNetworkInterface &iface : QNetworkInterface::allInterfaces()) {
        if ((iface.flags() & QNetworkInterface::IsUp) && (iface.flags() & QNetworkInterface::IsRunning)) {
            for (const QNetworkAddressEntry &ifaceAddress : iface.addressEntries()) {
                QHostAddress sourceAddress = ifaceAddress.ip();
                if (sourceAddress.protocol() == QAbstractSocket::IPv4Protocol && sourceAddress != QHostAddress::LocalHost) {
#ifdef Q_OS_MAC
                    if (isPrivateOverlay(sourceAddress)) {
                        continue;
                    }
#endif
                    if (sendSocket.bind(sourceAddress)) {
                        sendUdpIdentityPacket(sendSocket, broadcasts);
                        sendSocket.close();
                    }
                }
            }
        }
    }
}

void LanLinkProvider::sendUdpIdentityPacket(QUdpSocket &socket, const QList<QHostAddress> &addresses)
{
    DeviceInfo myDeviceInfo = KdeConnectConfig::instance().deviceInfo();
    NetworkPacket identityPacket = myDeviceInfo.toIdentityPacket();
    identityPacket.set(QStringLiteral("tcpPort"), m_tcpPort);
    const QByteArray payload = identityPacket.serialize();

    for (auto &address : addresses) {
        qint64 bytes = socket.writeDatagram(payload, address, UDP_PORT);
        if (bytes == -1 && socket.error() == QAbstractSocket::DatagramTooLargeError) {
            // On macOS and FreeBSD, UDP broadcasts larger than MTU get dropped. See:
            // https://opensource.apple.com/source/xnu/xnu-3789.1.32/bsd/netinet/ip_output.c.auto.html#:~:text=/*%20don%27t%20allow%20broadcast%20messages%20to%20be%20fragmented%20*/
            // We remove the capabilities to reduce the size of the packet.
            // This should only happen for broadcasts, so UDP packets sent from MDNS discoveries should still work.
            qWarning() << "Identity packet to" << address << "got rejected because it was too large. Retrying without including the capabilities";
            identityPacket.set(QStringLiteral("outgoingCapabilities"), QStringList());
            identityPacket.set(QStringLiteral("incomingCapabilities"), QStringList());
            const QByteArray smallPayload = identityPacket.serialize();
            socket.writeDatagram(smallPayload, address, UDP_PORT);
        }
    }
}

// I'm the existing device, a new device is kindly introducing itself.
// I will create a TcpSocket and try to connect. This can result in either tcpSocketConnected() or connectError().
void LanLinkProvider::udpBroadcastReceived()
{
    while (m_udpSocket.hasPendingDatagrams()) {
        const auto received = m_udpSocket.receiveDatagram(MAX_IDENTITY_PACKET_SIZE + 1);
        const auto datagram = received.data();
        const auto sender = received.senderAddress();
        processIdentityDatagram(sender, datagram, false);
    }
}

void LanLinkProvider::processIdentityDatagram(const QHostAddress &sender, const QByteArray &datagram, bool embedded)
{
    if (m_disabled || datagram.size() > MAX_IDENTITY_PACKET_SIZE || (sender.isLoopback() && !m_testMode) || !acceptsPeer(sender)) {
        return;
    }

    std::shared_ptr<NetworkPacket> receivedPacket = std::shared_ptr<NetworkPacket>{new NetworkPacket()};
    bool success = NetworkPacket::unserialize(datagram, receivedPacket.get());

    // qCDebug(KDECONNECT_CORE) << "Datagram " << datagram.data() ;

    if (!success) {
        qCDebug(KDECONNECT_CORE) << "Could not unserialize UDP packet";
        return;
    }

    if (!DeviceInfo::isValidIdentityPacket(receivedPacket.get())) {
        qCWarning(KDECONNECT_CORE) << "Invalid identity packet received";
        return;
    }

    QString deviceId = receivedPacket->get<QString>(QStringLiteral("deviceId"));

    if (deviceId == KdeConnectConfig::instance().deviceId() || m_pausedDevices.contains(deviceId)) {
        // qCDebug(KDECONNECT_CORE) << "Ignoring my own broadcast";
        return;
    }

#ifdef Q_OS_MAC
    const auto *existing = m_links.value(deviceId);
    if (existing && existing->isConnected() && (!isPrivateOverlay(existing->hostAddress()) || isPrivateOverlay(sender))) {
        return;
    }
#endif
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastConnectionTime.size() >= 2048) {
        m_lastConnectionTime.clear();
    }
    if (m_lastConnectionTime[deviceId] + MILLIS_DELAY_BETWEEN_CONNECTIONS_TO_SAME_DEVICE > now) {
        qCDebug(KDECONNECT_CORE) << "Discarding second UPD packet from the same device" << deviceId << "received too quickly";
        return;
    }
    m_lastConnectionTime[deviceId] = now;

    int tcpPort = receivedPacket->get<int>(QStringLiteral("tcpPort"));
    if (tcpPort < MIN_TCP_PORT || tcpPort > MAX_TCP_PORT) {
        qCDebug(KDECONNECT_CORE) << "TCP port outside of kdeconnect's range";
        return;
    }

    bool isDeviceTrusted = KdeConnectConfig::instance().trustedDevices().contains(deviceId);
    int protocolVersion = receivedPacket->get<int>(QStringLiteral("protocolVersion"), 0);
    if (isDeviceTrusted && isProtocolDowngrade(deviceId, protocolVersion)) {
        qCWarning(KDECONNECT_CORE) << "Refusing to connect to a device using an older protocol version. Ignoring " << deviceId;
        return;
    }

    // qCDebug(KDECONNECT_CORE) << "Received Udp identity packet from" << sender << " asking for a tcp connection on port " << tcpPort;

    QSslSocket *socket = new QSslSocket(this);
    socket->setProxy(QNetworkProxy::NoProxy);
    if (embedded && !configureTailnetSocket(socket, sender)) {
        socket->deleteLater();
        return;
    }
    connect(socket, &QAbstractSocket::errorOccurred, this, [this, socket, sender](QAbstractSocket::SocketError socketError) {
        connectError(socket, sender, socketError);
    });
    connect(socket, &QAbstractSocket::connected, this, [this, socket, receivedPacket, sender]() {
        tcpSocketConnected(socket, receivedPacket, sender);
    });
    socket->connectToHost(sender, tcpPort);
}

void LanLinkProvider::connectError(QSslSocket *socket, QHostAddress sender, QAbstractSocket::SocketError socketError)
{
    qCDebug(KDECONNECT_CORE) << "Socket error" << socketError;
    qCDebug(KDECONNECT_CORE) << "Fallback (1), try reverse connection (send udp packet)" << socket->errorString();
    NetworkPacket np = KdeConnectConfig::instance().deviceInfo().toIdentityPacket();
    np.set(QStringLiteral("tcpPort"), m_tcpPort);
    if (!m_disabled && acceptsPeer(sender)) {
        if (usesEmbeddedTailnet(socket)) {
            sendTailnetIdentity(sender);
        } else {
            m_udpSocket.writeDatagram(np.serialize(), sender, UDP_PORT);
        }
    }

    // The socket we created didn't work, and we didn't manage
    // to create a LanDeviceLink from it, deleting everything.
    socket->deleteLater();
}

// We received a UDP packet and answered by connecting to them by TCP. This gets called on a successful connection.
// TODO: When we support protocol version 8 only, this method doesn't need to take a networkpacket, just deviceId and protocolVersion
void LanLinkProvider::tcpSocketConnected(QSslSocket *socket, std::shared_ptr<NetworkPacket> receivedPacket, QHostAddress sender)
{
    disconnect(socket, &QAbstractSocket::errorOccurred, this, nullptr);

    configureSocket(socket);

    // If socket disconnects due to any reason after connection, link on ssl failure
    connect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);

    const QString &deviceId = receivedPacket->get<QString>(QStringLiteral("deviceId"));
    const int protocolVersion = receivedPacket->get<int>(QStringLiteral("protocolVersion"));

    NetworkPacket np2 = KdeConnectConfig::instance().deviceInfo().toIdentityPacket();
    np2.set(QStringLiteral("targetDeviceId"), deviceId);
    np2.set(QStringLiteral("targetProtocolVersion"), protocolVersion);
    socket->write(np2.serialize());
    bool success = socket->waitForBytesWritten();

    if (success) {
        qCDebug(KDECONNECT_CORE) << "TCP connection done (i'm the existing device)";

        // if ssl supported
        bool isDeviceTrusted = KdeConnectConfig::instance().trustedDevices().contains(deviceId);
        configureSslSocket(socket, deviceId, isDeviceTrusted);

        qCDebug(KDECONNECT_CORE) << "Starting server ssl (I'm the client TCP socket)";

        connect(socket, &QSslSocket::encrypted, this, [this, socket, receivedPacket]() {
            encrypted(socket, receivedPacket);
        });

        connect(socket, &QSslSocket::sslErrors, this, &LanLinkProvider::sslErrors);

        socket->startServerEncryption();
    } else {
        // The socket doesn't seem to work, so we can't create the connection.

        qCDebug(KDECONNECT_CORE) << "Fallback (2), try reverse connection (send udp packet)";
        if (!m_disabled && acceptsPeer(sender)) {
            if (usesEmbeddedTailnet(socket)) {
                sendTailnetIdentity(sender);
            } else {
                m_udpSocket.writeDatagram(np2.serialize(), sender, UDP_PORT);
            }
        }

        // Disconnect should trigger deleteLater
        socket->abort();
    }
}

void LanLinkProvider::encrypted(QSslSocket *socket, std::shared_ptr<NetworkPacket> identityPacket)
{
    qCDebug(KDECONNECT_CORE) << "Socket successfully established an SSL connection";

    Q_ASSERT(socket->mode() != QSslSocket::UnencryptedMode);

    QString deviceId = identityPacket->get<QString>(QStringLiteral("deviceId"));
    int protocolVersion = identityPacket->get<int>(QStringLiteral("protocolVersion"), -1);
    if (protocolVersion >= 8) {
        connect(socket, &QIODevice::readyRead, this, [this, socket, protocolVersion, deviceId]() {
            if (socket->bytesAvailable() > MAX_IDENTITY_PACKET_SIZE) {
                qCWarning(KDECONNECT_CORE) << "Remote device sent a packet too large";
                socket->abort();
                return;
            }
            if (!socket->canReadLine()) {
                // This can happen if the packet is large enough to be split in two chunks
                return;
            }
            disconnect(socket, &QIODevice::readyRead, nullptr, nullptr);
            QByteArray identityString = socket->readLine();
            NetworkPacket secureIdentityPacket;
            bool success = NetworkPacket::unserialize(identityString, &secureIdentityPacket);
            if (!success || !DeviceInfo::isValidIdentityPacket(&secureIdentityPacket)) {
                qCWarning(KDECONNECT_CORE) << "Remote device doesn't correctly implement protocol version 8";
                socket->abort();
                return;
            }
            int newProtocolVersion = secureIdentityPacket.get<int>(QStringLiteral("protocolVersion"), 0);
            if (newProtocolVersion != protocolVersion) {
                qCWarning(KDECONNECT_CORE) << "Protocol version changed half-way through the handshake:" << protocolVersion << "->" << newProtocolVersion;
                socket->abort();
                return;
            }
            QString newDeviceId = secureIdentityPacket.get<QString>(QStringLiteral("deviceId"));
            if (newDeviceId != deviceId) {
                qCWarning(KDECONNECT_CORE) << "Device ID changed half-way through the handshake:" << deviceId << "->" << newDeviceId;
                socket->abort();
                return;
            }
            DeviceInfo deviceInfo = DeviceInfo::FromIdentityPacketAndCert(secureIdentityPacket, socket->peerCertificate());

            addLink(socket, deviceInfo);
        });

        NetworkPacket myIdentity = KdeConnectConfig::instance().deviceInfo().toIdentityPacket();
        socket->write(myIdentity.serialize());
        socket->flush();
    } else {
        DeviceInfo deviceInfo = DeviceInfo::FromIdentityPacketAndCert(*identityPacket, socket->peerCertificate());
        addLink(socket, deviceInfo);
    }
}

void LanLinkProvider::sslErrors(const QList<QSslError> &errors)
{
    bool fatal = false;
    for (const QSslError &error : errors) {
        if (error.error() != QSslError::SelfSignedCertificate) {
            qCCritical(KDECONNECT_CORE) << "Disconnecting due to fatal SSL Error: " << error;
            fatal = true;
        } else {
            qCDebug(KDECONNECT_CORE) << "Ignoring self-signed cert error";
        }
    }

    if (fatal) {
        QSslSocket *socket = qobject_cast<QSslSocket *>(sender());
        if (socket) {
            // Disconnect should trigger deleteLater
            socket->abort();
        }
    }
}

// I'm the new device and this is the answer to my UDP identity packet (no data received yet). They are connecting to us through TCP, and they should send an
// identity.
void LanLinkProvider::newTcpConnection()
{
    qCDebug(KDECONNECT_CORE) << "LanLinkProvider newTcpConnection";

    while (m_server->hasPendingConnections()) {
        QSslSocket *socket = m_server->nextPendingConnection();
        if (!acceptsPeer(socket->peerAddress())) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        connect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);
        acceptIdentitySocket(socket);
    }
}

void LanLinkProvider::acceptIdentitySocket(QSslSocket *socket)
{
    configureSocket(socket);
    // This socket is still managed by us (and child of the QTcpServer), if
    // it disconnects before we manage to pass it to a LanDeviceLink, it's
    // our responsibility to delete it. We do so with this connection.
    connect(socket, &QIODevice::readyRead, this, &LanLinkProvider::tcpPacketReceived);

    QTimer *timer = new QTimer(socket);
    timer->setSingleShot(true);
    timer->setInterval(usesEmbeddedTailnet(socket) ? 5000 : 1000);
    connect(socket, &QSslSocket::encrypted, timer, &QObject::deleteLater);
    connect(timer, &QTimer::timeout, socket, [socket] {
        qCWarning(KDECONNECT_CORE) << "LanLinkProvider/newTcpConnection: Host timed out without sending any identity." << socket->peerAddress();
        socket->abort();
    });
    timer->start();
    if (socket->bytesAvailable()) {
        QMetaObject::invokeMethod(socket, "readyRead", Qt::QueuedConnection);
    }
}

// I'm the new device and this is the TCP response to my UDP identity packet
void LanLinkProvider::tcpPacketReceived()
{
    QSslSocket *socket = qobject_cast<QSslSocket *>(sender());
    if (socket->bytesAvailable() > MAX_IDENTITY_PACKET_SIZE) {
        qCWarning(KDECONNECT_CORE) << "LanLinkProvider/newTcpConnection: Suspiciously long identity package received. Closing connection."
                                   << socket->peerAddress() << socket->bytesAvailable();
        socket->abort();
        return;
    }

    if (!socket->canReadLine()) {
        // This can happen if the packet is large enough to be split in two chunks
        return;
    }

    const QByteArray data = socket->readLine();

    qCDebug(KDECONNECT_CORE) << "LanLinkProvider received reply:" << data;

    std::shared_ptr<NetworkPacket> np = std::shared_ptr<NetworkPacket>{new NetworkPacket()};
    bool success = NetworkPacket::unserialize(data, np.get());

    if (!success) {
        return;
    }

    if (!DeviceInfo::isValidIdentityPacket(np.get())) {
        qCWarning(KDECONNECT_CORE) << "Invalid identity packet received";
        return;
    }

    QString targetDeviceId = np->get<QString>(QStringLiteral("targetDeviceId"));
    int targetProtocolVersion = np->get<int>(QStringLiteral("targetProtocolVersion"), -1);
    if (!targetDeviceId.isEmpty() && targetDeviceId != KdeConnectConfig::instance().deviceId()) {
        qCWarning(KDECONNECT_CORE) << "Received a connection request for a device that isn't me:" << targetDeviceId;
        return;
    }
    if (targetProtocolVersion != -1 && targetProtocolVersion != NetworkPacket::s_protocolVersion) {
        qCWarning(KDECONNECT_CORE) << "Received a connection request for a protocol version that isn't mine:" << targetProtocolVersion;
        return;
    }

    const QString &deviceId = np->get<QString>(QStringLiteral("deviceId"));

    bool isDeviceTrusted = KdeConnectConfig::instance().trustedDevices().contains(deviceId);
    int protocolVersion = np->get<int>(QStringLiteral("protocolVersion"), 0);
    if (isDeviceTrusted && isProtocolDowngrade(deviceId, protocolVersion)) {
        qCWarning(KDECONNECT_CORE) << "Refusing to connect to a device using an older protocol version" << protocolVersion << ". Ignoring" << deviceId;
        return;
    }

    // qCDebug(KDECONNECT_CORE) << "Handshaking done (i'm the new device)";

    // This socket will now be owned by the LanDeviceLink or we don't want more data to be received, forget about it
    disconnect(socket, &QIODevice::readyRead, this, &LanLinkProvider::tcpPacketReceived);

    configureSslSocket(socket, deviceId, isDeviceTrusted);

    qCDebug(KDECONNECT_CORE) << "Starting client ssl (but I'm the server TCP socket)";

    connect(socket, &QSslSocket::encrypted, this, [this, socket, np]() {
        encrypted(socket, np);
    });

    if (isDeviceTrusted) {
        connect(socket, &QSslSocket::sslErrors, this, &LanLinkProvider::sslErrors);
    }

    socket->startClientEncryption(); // Will call encrypted()
}

bool LanLinkProvider::isProtocolDowngrade(const QString &deviceId, int protocolVersion) const
{
    int lastKnownProtocolVersion = KdeConnectConfig::instance().getTrustedDeviceProtocolVersion(deviceId);
    return lastKnownProtocolVersion > protocolVersion;
}

void LanLinkProvider::onLinkDestroyed(const QString &deviceId, DeviceLink *oldPtr)
{
    qCDebug(KDECONNECT_CORE) << "LanLinkProvider deviceLinkDestroyed" << deviceId;
    DeviceLink *link = m_links.take(deviceId);
    Q_ASSERT(link == oldPtr);
}

void LanLinkProvider::configureSslSocket(QSslSocket *socket, const QString &deviceId, bool isDeviceTrusted)
{
    // Configure for ssl
    QSslConfiguration sslConfig;
    sslConfig.setLocalCertificate(KdeConnectConfig::instance().certificate());
    sslConfig.setPrivateKey(KdeConnectConfig::instance().privateKey());

    if (isDeviceTrusted) {
        QSslCertificate certificate = KdeConnectConfig::instance().getTrustedDeviceCertificate(deviceId);
        sslConfig.setCaCertificates({certificate});
        sslConfig.setPeerVerifyMode(QSslSocket::VerifyPeer);
    } else {
        sslConfig.setPeerVerifyMode(QSslSocket::QueryPeer);
    }
    socket->setSslConfiguration(sslConfig);
    socket->setPeerVerifyName(deviceId);

    // Usually SSL errors are only bad for trusted devices. Uncomment this section to log errors in any case, for debugging.
    // connect(socket, &QSslSocket::sslErrors, [](const QList<QSslError>& errors)
    // {
    //      for (const QSslError& error : errors) {
    //          qCDebug(KDECONNECT_CORE) << "SSL Error:" << error.errorString();
    //      }
    // });
}

void LanLinkProvider::configureSocket(QSslSocket *socket)
{
    socket->setSocketOption(QAbstractSocket::KeepAliveOption, QVariant(1));

#if defined(TCP_KEEPIDLE) || defined(Q_OS_MACOS)
    // Detect dead connections in ~60s instead of the Linux default ~7875s.
    // Without this, a phone that silently disappears (e.g. WiFi off) leaves a
    // stale connection where isReachable() remains true and sends fail without
    // any user-visible error (BUG 476747).
    int fd = socket->socketDescriptor();
    if (fd >= 0) {
        int idle = 30; // seconds before first keepalive probe
        int intvl = 10; // seconds between probes
        int cnt = 3; // failed probes before connection is dropped
#ifdef Q_OS_MACOS
        setsockopt(fd, IPPROTO_TCP, TCP_KEEPALIVE, &idle, sizeof(idle));
#else
        setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof(idle));
#endif
        setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof(intvl));
        setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof(cnt));
    }
#endif
}

void LanLinkProvider::addLink(QSslSocket *socket, const DeviceInfo &deviceInfo)
{
    if (!acceptsPeer(peerAddress(socket)) || m_disabled || m_pausedDevices.contains(deviceInfo.id)) {
        socket->abort();
        return;
    }

    QString certDeviceId = socket->peerCertificate().subjectDisplayName();
    DBusHelper::filterNonExportableCharacters(certDeviceId);
    if (deviceInfo.id != certDeviceId) {
        socket->abort();
        qCWarning(KDECONNECT_CORE) << "DeviceID in cert doesn't match deviceID in identity packet." << deviceInfo.id << "vs" << certDeviceId;
        return;
    }

    // Socket disconnection will now be handled by LanDeviceLink
    disconnect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);

    LanDeviceLink *deviceLink;
    // Do we have a link for this device already?
    QMap<QString, LanDeviceLink *>::iterator linkIterator = m_links.find(deviceInfo.id);
    if (linkIterator != m_links.end()) {
        deviceLink = linkIterator.value();
        if (deviceLink->deviceInfo().certificate != deviceInfo.certificate) {
            qWarning() << "LanLink was asked to replace a socket but the certificate doesn't match, aborting";
            socket->abort();
            socket->deleteLater();
            return;
        }
#ifdef Q_OS_MAC
        if (deviceLink->isConnected() && !isPrivateOverlay(deviceLink->hostAddress()) && isPrivateOverlay(peerAddress(socket))) {
            socket->abort();
            socket->deleteLater();
            return;
        }
#endif
        deviceLink->reset(socket);
    } else {
        bool isDeviceTrusted = KdeConnectConfig::instance().trustedDevices().contains(deviceInfo.id);
        if (!isDeviceTrusted && m_links.size() > MAX_UNPAIRED_CONNECTIONS) {
            qCWarning(KDECONNECT_CORE) << "Too many unpaired devices to remember them all. Ignoring" << deviceInfo.id;
            socket->abort();
            socket->deleteLater();
            return;
        }
        deviceLink = new LanDeviceLink(deviceInfo, this, socket);
        // Socket disconnection will now be handled by LanDeviceLink
        disconnect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);
        m_links[deviceInfo.id] = deviceLink;
    }
    Q_EMIT onConnectionReceived(deviceLink);
}

#include "moc_lanlinkprovider.cpp"
