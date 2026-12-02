// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include "capture.h"

#include <QElapsedTimer>
#include <QTimer>
#include <core/kdeconnectplugin.h>

class ScreenPlugin : public KdeConnectPlugin
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kdeconnect.device.rakshakscreen")

public:
    explicit ScreenPlugin(QObject *parent, const QVariantList &args);
    ~ScreenPlugin() override;
    QString dbusPath() const override;
    void receivePacket(const NetworkPacket &packet) override;

    Q_SCRIPTABLE QString sessionState() const;
    Q_SCRIPTABLE bool sharingAllowed() const;
    Q_SCRIPTABLE QStringList displays() const;

public Q_SLOTS:
    Q_SCRIPTABLE void setSharingAllowed(bool allowed);
    Q_SCRIPTABLE void request();
    Q_SCRIPTABLE void allow(int display, int height, int fps);
    Q_SCRIPTABLE void stop();

Q_SIGNALS:
    Q_SCRIPTABLE void sessionStateChanged(const QString &state);
    Q_SCRIPTABLE void sharingAllowedChanged(bool allowed);
    Q_SCRIPTABLE void frameReceived(const QString &jpeg);

private:
    enum class State {
        Idle,
        Requested,
        Pending,
        Viewing,
        Sharing
    };

    void setState(State state, const QString &message = QString());
    void finish(bool sendStop, const QString &message = QString());
    bool send(const QString &action, const QString &jpeg = QString());
    void sendFrame(const QByteArray &jpeg);
    void receiveFrame(const QString &jpeg);
    void checkSession();

    State m_state = State::Idle;
    QString m_message = QStringLiteral("idle");
    QString m_session;
    QTimer m_timer;
    QElapsedTimer m_sessionAge;
    QElapsedTimer m_peerHeartbeat;
    QElapsedTimer m_lastFrame;
    QElapsedTimer m_lastRequest;
    RakshakCapture m_capture;
};
