// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QHostAddress>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QProcess>
#include <QSet>
#include <QTimer>

class RakshakTailnet final : public QObject
{
    Q_OBJECT

public:
    explicit RakshakTailnet(QObject *parent);
    ~RakshakTailnet() override;
    void start(quint16 receiverPort);
    void stop();
    void action(const QString &action);
    QString snapshot() const;
    bool online() const;
    bool running() const;
    QNetworkProxy proxy() const;
    bool authenticate(const QByteArray &line, QHostAddress &address) const;
    void sendIdentity(const QHostAddress &address, const QByteArray &payload);
    bool registerPort(quint16 port, const QHostAddress &peer);
    void unregisterPort(quint16 port);

Q_SIGNALS:
    void statusChanged();
    void datagram(const QHostAddress &address, const QByteArray &payload);
    void portRegistered(quint16 port);

private:
    bool write(const QJsonObject &command);
    void readOutput();
    void setStatus(const QJsonObject &status);

    QProcess m_process;
    QTimer m_retry;
    quint16 m_receiverPort = 0;
    QByteArray m_token;
    QJsonObject m_status;
    quint16 m_proxyPort = 0;
    quint16 m_restartPort = 0;
    bool m_requestedStop = false;
};
