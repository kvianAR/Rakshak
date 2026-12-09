// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "rakshaktailnet.h"
#include "core/kdeconnectconfig.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QProcessEnvironment>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>
#include <utility>

namespace
{
bool validOverlayV4(const QHostAddress &address)
{
    return address.isInSubnet(QHostAddress(QStringLiteral("100.64.0.0")), 10);
}
}

RakshakTailnet::RakshakTailnet(QObject *parent)
    : QObject(parent)
{
    m_retry.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        if (!m_requestedStop) {
            start(m_receiverPort);
        }
    });
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &RakshakTailnet::readOutput);
    connect(&m_process, &QProcess::started, this, [this] {
        write({{QStringLiteral("Op"), QStringLiteral("initialize")}, {QStringLiteral("Token"), QString::fromLatin1(m_token)}});
    });
    connect(&m_process, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        m_proxyPort = 0;
        m_token.clear();
        const auto state = m_status.value(QStringLiteral("state")).toString();
        if (state != QStringLiteral("SignedOut")) {
            setStatus({{QStringLiteral("state"), m_requestedStop ? QStringLiteral("Off") : QStringLiteral("Error")}});
        }
        if (const auto port = std::exchange(m_restartPort, 0)) {
            m_receiverPort = port;
            m_requestedStop = false;
            m_retry.start(0);
        } else if (!m_requestedStop && state != QStringLiteral("SignedOut")) {
            m_retry.start(5000);
        }
    });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && !m_requestedStop) {
            setStatus({{QStringLiteral("state"), QStringLiteral("Error")}});
            m_retry.start(5000);
        }
    });
    m_process.setStandardErrorFile(QProcess::nullDevice());
}

RakshakTailnet::~RakshakTailnet()
{
    stop();
    if (m_process.state() != QProcess::NotRunning && !m_process.waitForFinished(1500)) {
        m_process.kill();
        m_process.waitForFinished(1500);
    }
}

void RakshakTailnet::start(quint16 receiverPort)
{
    if (!receiverPort) {
        return;
    }
    if (running()) {
        if (m_requestedStop) {
            m_restartPort = receiverPort;
        }
        return;
    }
    m_retry.stop();
    m_receiverPort = receiverPort;
    m_requestedStop = false;
    m_proxyPort = 0;
    QByteArray token(32, '\0');
    auto *rng = QRandomGenerator::system();
    for (char &byte : token) {
        byte = char(rng->bounded(256));
    }
    m_token = token.toHex();
    auto env = QProcessEnvironment::systemEnvironment();
    for (const QString &key : env.keys()) {
        if (key.startsWith(QStringLiteral("TS_"))) {
            env.remove(key);
        }
    }
    m_process.setProcessEnvironment(env);
    m_process.setProgram(QCoreApplication::applicationDirPath() + QStringLiteral("/rakshak-tailnet"));
    auto &config = KdeConnectConfig::instance();
    static const QRegularExpression invalidHost(QStringLiteral("[^a-z0-9]+"));
    auto label = config.name().toLower().replace(invalidHost, QStringLiteral("-")).left(32);
    label.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    const auto name = QStringLiteral("rakshak-%1%2").arg(label.isEmpty() ? QString() : label + QLatin1Char('-'), config.deviceId().left(8).toLower());
    const auto dir = config.baseConfigDir().filePath(QStringLiteral("rakshak-tailnet"));
    m_process.setArguments(
        {QStringLiteral("--state-dir"), dir, QStringLiteral("--hostname"), name, QStringLiteral("--local-port"), QString::number(receiverPort)});
    setStatus({{QStringLiteral("state"), QStringLiteral("Starting")}});
    m_process.start();
}

void RakshakTailnet::stop()
{
    m_requestedStop = true;
    m_restartPort = 0;
    m_retry.stop();
    if (running()) {
        write({{QStringLiteral("Op"), QStringLiteral("stop")}});
        m_process.closeWriteChannel();
    }
    m_proxyPort = 0;
    setStatus({{QStringLiteral("state"), QStringLiteral("Off")}});
}

void RakshakTailnet::action(const QString &action)
{
    if (action == QStringLiteral("logout")) {
        m_requestedStop = true;
        m_restartPort = 0;
        m_retry.stop();
    }
    if (action == QStringLiteral("logout") || action == QStringLiteral("login")) {
        write({{QStringLiteral("Op"), action}});
    }
}

QString RakshakTailnet::snapshot() const
{
    return QString::fromUtf8(QJsonDocument(m_status).toJson(QJsonDocument::Compact));
}

bool RakshakTailnet::online() const
{
    return m_proxyPort && m_status.value(QStringLiteral("state")) == QStringLiteral("Running");
}

bool RakshakTailnet::running() const
{
    return m_process.state() != QProcess::NotRunning;
}

QNetworkProxy RakshakTailnet::proxy() const
{
    return QNetworkProxy(QNetworkProxy::Socks5Proxy, QStringLiteral("127.0.0.1"), m_proxyPort, QStringLiteral("rakshak"), QString::fromLatin1(m_token));
}

bool RakshakTailnet::authenticate(const QByteArray &line, QHostAddress &address) const
{
    if (m_token.isEmpty() || !online() || line.size() < 67 || line.at(64) != ' ') {
        return false;
    }
    unsigned char mismatch = 0;
    for (qsizetype i = 0; i < m_token.size(); ++i) {
        mismatch |= static_cast<unsigned char>(line.at(i) ^ m_token.at(i));
    }
    if (mismatch || !address.setAddress(QString::fromLatin1(line.mid(65).trimmed()))) {
        return false;
    }
    return validOverlayV4(address);
}

void RakshakTailnet::sendIdentity(const QHostAddress &address, const QByteArray &payload)
{
    if (online() && validOverlayV4(address) && payload.size() <= 8192) {
        write({{QStringLiteral("Op"), QStringLiteral("identity")},
               {QStringLiteral("IP"), address.toString()},
               {QStringLiteral("Data"), QString::fromLatin1(payload.toBase64())}});
    }
}

bool RakshakTailnet::registerPort(quint16 port, const QHostAddress &peer)
{
    if (!online() || !validOverlayV4(peer)) {
        return false;
    }
    return write({{QStringLiteral("Op"), QStringLiteral("register")}, {QStringLiteral("Port"), int(port)}, {QStringLiteral("IP"), peer.toString()}});
}

void RakshakTailnet::unregisterPort(quint16 port)
{
    write({{QStringLiteral("Op"), QStringLiteral("unregister")}, {QStringLiteral("Port"), int(port)}});
}

bool RakshakTailnet::write(const QJsonObject &command)
{
    if (m_process.state() == QProcess::Running && m_process.bytesToWrite() < 128 * 1024) {
        const auto payload = QJsonDocument(command).toJson(QJsonDocument::Compact) + '\n';
        return m_process.write(payload) == payload.size();
    }
    return false;
}

void RakshakTailnet::readOutput()
{
    while (m_process.canReadLine()) {
        const auto raw = m_process.readLine();
        if (raw.size() > 256 * 1024) {
            continue;
        }
        const auto event = QJsonDocument::fromJson(raw).object();
        const auto op = event.value(QStringLiteral("op")).toString();
        if (op == QStringLiteral("ready")) {
            m_proxyPort = quint16(event.value(QStringLiteral("port")).toInt());
        } else if (op == QStringLiteral("status") && !m_requestedStop) {
            auto status = event;
            const QUrl url(status.value(QStringLiteral("url")).toString());
            if (url.scheme() != QStringLiteral("https") || url.host() != QStringLiteral("login.tailscale.com") || !url.userInfo().isEmpty()) {
                status.remove(QStringLiteral("url"));
            }
            setStatus(status);
        } else if (op == QStringLiteral("identity") && online()) {
            const QHostAddress ip(event.value(QStringLiteral("ip")).toString());
            const auto decoded = QByteArray::fromBase64(event.value(QStringLiteral("data")).toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
            if (validOverlayV4(ip) && !decoded.isEmpty() && decoded.size() <= 8192) {
                Q_EMIT datagram(ip, decoded);
            }
        } else if (op == QStringLiteral("registered") && online()) {
            Q_EMIT portRegistered(quint16(event.value(QStringLiteral("port")).toInt()));
        }
    }
}

void RakshakTailnet::setStatus(const QJsonObject &status)
{
    if (status != m_status) {
        m_status = status;
        Q_EMIT statusChanged();
    }
}

#include "moc_rakshaktailnet.cpp"
