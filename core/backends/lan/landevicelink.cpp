/**
 * SPDX-FileCopyrightText: 2013 Albert Vaca <albertvaka@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "landevicelink.h"

#include <QTimer>

#include <KLocalizedString>

#include "backends/linkprovider.h"
#include "core_debug.h"
#include "daemon.h"
#include "kdeconnectconfig.h"
#include "lanlinkprovider.h"
#include "plugins/share/shareplugin.h"

// This is a huge size for a single packet, but I'm being conservative given there wasn't a limit before and I don't want to break things
static const int MAX_PACKET_SIZE = 32 * 1024 * 1024;

LanDeviceLink::LanDeviceLink(const DeviceInfo &deviceInfo, LanLinkProvider *parent, QSslSocket *socket)
    : DeviceLink(deviceInfo.id, parent)
    , m_socket(nullptr)
    , m_deviceInfo(deviceInfo)
{
    reset(socket);
}

void LanDeviceLink::reset(QSslSocket *socket)
{
    if (m_socket) {
        disconnect(m_socket, &QAbstractSocket::disconnected, this, nullptr);
        delete m_socket;
    }

    m_socket = socket;
    socket->setParent(this);

    connect(socket, &QAbstractSocket::disconnected, this, [this, socket]() {
        QTimer::singleShot(0, this, [this, socket]() {
            if (m_socket == socket) {
                delete this;
            }
        });
    });
    connect(socket, &QAbstractSocket::readyRead, this, &LanDeviceLink::dataReceived);
}

void LanDeviceLink::disconnectLink()
{
    m_socket->abort();
}

bool LanDeviceLink::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

bool LanDeviceLink::usesEmbeddedTailnet() const
{
    return LanLinkProvider::usesEmbeddedTailnet(m_socket);
}

QHostAddress LanDeviceLink::hostAddress() const
{
    if (!m_socket) {
        return QHostAddress::Null;
    }
    QHostAddress addr = LanLinkProvider::peerAddress(m_socket);
    if (addr.protocol() == QAbstractSocket::IPv6Protocol) {
        bool success;
        QHostAddress convertedAddr = QHostAddress(addr.toIPv4Address(&success));
        if (success) {
            qCDebug(KDECONNECT_CORE) << "Converting IPv6" << addr << "to IPv4" << convertedAddr;
            addr = convertedAddr;
        }
    }
    return addr;
}

bool LanDeviceLink::sendPacket(NetworkPacket &np)
{
    // FIXME: Remove packet-type-specific logic from the link
    if (np.type() == PACKET_TYPE_SHARE_REQUEST && np.payload()) {
        // A new file to share (even one with no payload, like an empty file, which still has a
        // payload device attached by SharePlugin::shareUrl() even though its size is 0). This
        // goes through the composite job so it gets counted and sequenced with the others.
        // Note: CompositeUploadJob strips the payload device before re-sending this packet as a
        // header once it's this file's turn, so that re-send falls through to the plain write
        // below instead of being mistaken for another new file and re-enqueued.
        Device *device = Daemon::instance()->getDevice(deviceId());
        if (device == nullptr) {
            qCWarning(KDECONNECT_CORE) << "Device disconnected" << deviceId();
            return false;
        }

        if (!m_compositeUploadJob || !m_compositeUploadJob->isRunning()) {
            m_compositeUploadJob =
                new CompositeUploadJob(device, true, usesEmbeddedTailnet() ? qobject_cast<LanLinkProvider *>(parent()) : nullptr, hostAddress());
        }

        m_compositeUploadJob->addSubjob(new UploadJob(np));

        if (!m_compositeUploadJob->isRunning()) {
            m_compositeUploadJob->start();
        }

        return true;
    } else if (np.payload() && np.hasPayload()) { // Infinite stream
        Device *device = Daemon::instance()->getDevice(deviceId());
        if (device == nullptr) {
            qCWarning(KDECONNECT_CORE) << "Device disconnected" << deviceId();
            return false;
        }

        CompositeUploadJob *fireAndForgetJob =
            new CompositeUploadJob(device, false, usesEmbeddedTailnet() ? qobject_cast<LanLinkProvider *>(parent()) : nullptr, hostAddress());
        fireAndForgetJob->addSubjob(new UploadJob(np));
        fireAndForgetJob->start();

        return true;
    } else {
        if (np.type() == QStringLiteral("rakshak.screen.v1") && np.has(QStringLiteral("jpeg"))
            && m_socket->bytesToWrite() + m_socket->encryptedBytesToWrite() > 1024 * 1024) {
            return false;
        }
        const auto written = m_socket->write(np.serialize());

        // Actually we can't detect if a packet is received or not. We keep TCP
        //"ESTABLISHED" connections that look legit (return true when we use them),
        // but that are actually broken (until keepalive detects that they are down).
        return (written != -1);
    }
}

void LanDeviceLink::dataReceived()
{
    while (m_socket->canReadLine()) {
        const QByteArray serializedPacket = m_socket->readLine(MAX_PACKET_SIZE + 1);
        if (!serializedPacket.endsWith('\n')) {
            qCWarning(KDECONNECT_CORE) << "Closing connection after an oversized packet";
            m_socket->abort();
            return;
        }
        NetworkPacket packet;
        bool success = NetworkPacket::unserialize(serializedPacket, &packet);
        if (!success) {
            // unserialize already logs
            continue;
        }

        if (packet.hasPayloadTransferInfo()) {
            const Device *device = Daemon::instance()->getDevice(deviceId());
            if (!device || !device->isPaired()) {
                continue;
            }
            const QVariantMap transferInfo = packet.payloadTransferInfo();
            bool validPort = false;
            const int port = transferInfo.value(QStringLiteral("port")).toInt(&validPort);
            if (!validPort || port <= 0 || port > 65535) {
                qCWarning(KDECONNECT_CORE) << "Ignoring payload with an invalid port";
                continue;
            }

            QSharedPointer<QSslSocket> socket(new QSslSocket);

            LanLinkProvider::configureSslSocket(socket.data(), deviceId(), true);

            // emit readChannelFinished when the socket gets disconnected. This seems to be a bug in upstream QSslSocket.
            // Needs investigation and upstreaming of the fix. QTBUG-62257
            connect(socket.data(), &QAbstractSocket::disconnected, socket.data(), &QAbstractSocket::readChannelFinished);

            const auto address = hostAddress();
            if (usesEmbeddedTailnet()) {
                auto *provider = qobject_cast<LanLinkProvider *>(parent());
                if (!provider || !provider->configureTailnetSocket(socket.data(), address)) {
                    continue;
                }
            }
            socket->connectToHostEncrypted(address.toString(), port, QIODevice::ReadWrite);
            packet.setPayload(socket, packet.payloadSize());
        }

        Q_EMIT receivedPacket(packet);
    }

    if (m_socket->bytesAvailable() >= MAX_PACKET_SIZE) {
        qCWarning(KDECONNECT_CORE) << "Closing connection after an oversized packet";
        m_socket->abort();
    }
}

#include "moc_landevicelink.cpp"
