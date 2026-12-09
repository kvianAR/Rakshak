// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QSettings>
#include <QTimer>

class RakshakRelay : public QObject
{
    Q_OBJECT

public:
    explicit RakshakRelay(QObject *parent);
    ~RakshakRelay() override;
    QString status() const;
    void action(const QString &action, const QString &value, const QString &code);

Q_SIGNALS:
    void statusChanged();

private:
    void start(const QString &op, const QString &code = {});
    void stop();
    void send(const QJsonObject &message);
    void connectClipboard();
    void handleHelperExit();
    void sendText(const QString &text);
    void refreshQueue();
    void receive();
    void updateState(const QString &state);
    void syncScreenshots();
    void scanScreenshots();

    QMetaObject::Connection m_clipboardConnection;
    QSettings m_settings;
    QProcess m_helper;
    QTimer m_screenshotTimer;
    QTimer m_restartTimer;
    QTimer m_queueTimer;
    QByteArray m_pairKey;
    QString m_queuedText;
    bool m_queueError = false;
    QString m_server;
    QString m_state = QStringLiteral("off");
    QString m_invite;
    QString m_verification;
    QString m_screenshotDir;
    QDateTime m_screenshotStart;
    QHash<QString, QDateTime> m_seenScreenshots;
    QByteArray m_input;
    int m_role = 0;
    bool m_approved = false;
    bool m_stopping = false;
};
