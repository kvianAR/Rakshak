// SPDX-License-Identifier: GPL-3.0-only
#include "rakshakrelay.h"
#include "rakshakrelayqueue.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonDocument>
#include <QUrl>

#include "kdeconnectconfig.h"
#include "macoskeychain.h"
#include "plugins/clipboard/clipboardlistener.h"

bool rakshakIsScreenshot(const QString &path);
QString rakshakScreenshotDirectory();
void rakshakCopyConcealed(const QString &text);

namespace
{
constexpr qsizetype MaxImageBytes = 8 * 1024 * 1024;
constexpr qsizetype MaxTextBytes = 1024 * 1024;
constexpr qsizetype MaxIPCBytes = MaxImageBytes * 4 / 3 + 4096;

QString queuePath()
{
    return KdeConnectConfig::instance().baseConfigDir().filePath(QStringLiteral("rakshak-relay-offline-text"));
}

QString keychainAccount()
{
    return KdeConnectConfig::instance().baseConfigDir().filePath(QStringLiteral("rakshak-relay-pair"));
}
}

RakshakRelay::RakshakRelay(QObject *parent)
    : QObject(parent)
    , m_settings(KdeConnectConfig::instance().baseConfigDir().filePath(QStringLiteral("rakshak-relay.ini")), QSettings::IniFormat)
    , m_server(m_settings.value(QStringLiteral("server")).toString())
{
    connect(&m_helper, &QProcess::readyReadStandardOutput, this, &RakshakRelay::receive);
    m_restartTimer.setSingleShot(true);
    m_restartTimer.setInterval(5000);
    connect(&m_restartTimer, &QTimer::timeout, this, [this] { action(QStringLiteral("resume"), {}, {}); });
    connect(&m_helper, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            handleHelperExit();
        }
    });
    connect(&m_helper, &QProcess::finished, this, &RakshakRelay::handleHelperExit);
    m_helper.setStandardErrorFile(QProcess::nullDevice());
    m_screenshotTimer.setInterval(1000);
    connect(&m_screenshotTimer, &QTimer::timeout, this, &RakshakRelay::scanScreenshots);
    syncScreenshots();
    m_queueTimer.setInterval(60'000);
    connect(&m_queueTimer, &QTimer::timeout, this, &RakshakRelay::refreshQueue);
    m_queueTimer.start();

    if (m_settings.value(QStringLiteral("enabled")).toBool()) {
        QTimer::singleShot(0, this, [this] { action(QStringLiteral("resume"), {}, {}); });
    } else if (m_settings.value(QStringLiteral("offlineText")).toBool() && QFile::exists(queuePath())) {
        if (RakshakKeychain::read(keychainAccount(), m_pairKey) == RakshakKeychain::ReadResult::Found) {
            refreshQueue();
        }
    }
}

RakshakRelay::~RakshakRelay()
{
    stop();
}

void RakshakRelay::connectClipboard()
{
    auto *clipboard = ClipboardListener::instance();
    m_clipboardConnection = connect(clipboard, &ClipboardListener::clipboardChanged, this, [this](const QVariant &value, ClipboardListener::ClipboardContentType type) {
        if (!KdeConnectConfig::instance().clipboardEnabled() || type == ClipboardListener::ClipboardContentTypePassword) {
            return;
        }
        const bool connected = m_state == QStringLiteral("connected");
        if (type == ClipboardListener::ClipboardContentTypeUnknown) {
            const auto text = value.toString();
            if (text.isEmpty() || text.toUtf8().size() > MaxTextBytes) {
                return;
            }
            if (connected && m_helper.bytesToWrite() <= MaxIPCBytes) {
                sendText(text);
            } else if (!connected && m_settings.value(QStringLiteral("enabled")).toBool()
                       && m_settings.value(QStringLiteral("offlineText")).toBool() && !m_pairKey.isEmpty()) {
                m_queueError = !RakshakRelayQueue::save(queuePath(), m_pairKey, text);
                refreshQueue();
                if (m_queueError) {
                    Q_EMIT statusChanged();
                }
            }
            return;
        }
        if (!connected || m_helper.bytesToWrite() > MaxIPCBytes) {
            return;
        }
        const QImage image = value.typeId() == QMetaType::QImage
            ? value.value<QImage>()
            : ClipboardListener::readImage(value.toUrl().toLocalFile(), MaxImageBytes);
        if (image.isNull() || qint64(image.width()) * image.height() > ClipboardListener::MaxImagePixels) {
            return;
        }
        QByteArray data;
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        if (image.save(&buffer, "PNG") && data.size() <= MaxImageBytes) {
            send({{QStringLiteral("op"), QStringLiteral("clipboard")},
                  {QStringLiteral("kind"), QStringLiteral("image")},
                  {QStringLiteral("data"), QString::fromLatin1(data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals))}});
        }
    });
}

void RakshakRelay::sendText(const QString &text)
{
    send({{QStringLiteral("op"), QStringLiteral("clipboard")},
          {QStringLiteral("kind"), QStringLiteral("text")},
          {QStringLiteral("data"), text}});
}

void RakshakRelay::refreshQueue()
{
    const bool previouslyQueued = !m_queuedText.isEmpty();
    if (!m_settings.value(QStringLiteral("offlineText")).toBool()) {
        m_queuedText.clear();
    } else if (!m_pairKey.isEmpty()) {
        m_queuedText = RakshakRelayQueue::read(queuePath(), m_pairKey);
        if (m_queuedText.isEmpty() && QFile::exists(queuePath())) {
            m_queueError = !QFile::remove(queuePath());
        }
    }
    if (previouslyQueued != !m_queuedText.isEmpty()) {
        Q_EMIT statusChanged();
    }
}

QString RakshakRelay::status() const
{
    return QString::fromUtf8(QJsonDocument(QJsonObject{
        {QStringLiteral("state"), m_state},
        {QStringLiteral("server"), m_server},
        {QStringLiteral("verification"), m_verification},
        {QStringLiteral("hasInvite"), !m_invite.isEmpty()},
        {QStringLiteral("hasPair"), m_settings.value(QStringLiteral("paired")).toBool()},
        {QStringLiteral("approved"), m_approved},
        {QStringLiteral("screenshots"), m_screenshotTimer.isActive()},
        {QStringLiteral("offlineText"), m_settings.value(QStringLiteral("offlineText")).toBool()},
        {QStringLiteral("queuedText"), !m_queuedText.isEmpty()},
        {QStringLiteral("queueError"), m_queueError},
    }).toJson(QJsonDocument::Compact));
}

void RakshakRelay::updateState(const QString &state)
{
    m_state = state;
    if (state != QStringLiteral("verify")) {
        m_verification.clear();
        m_approved = false;
    }
    if (state == QStringLiteral("expired") || state == QStringLiteral("declined") || state == QStringLiteral("error")) {
        m_invite.clear();
    }
    Q_EMIT statusChanged();
}

void RakshakRelay::handleHelperExit()
{
    if (m_stopping) {
        return;
    }
    if (m_settings.value(QStringLiteral("enabled")).toBool() && m_settings.value(QStringLiteral("paired")).toBool()) {
        updateState(QStringLiteral("offline"));
        m_restartTimer.start();
    } else if (m_state == QStringLiteral("connecting") || m_state == QStringLiteral("verify") || m_state == QStringLiteral("offline")) {
        updateState(QStringLiteral("error"));
    }
}

void RakshakRelay::stop()
{
    m_restartTimer.stop();
    QObject::disconnect(m_clipboardConnection);
    m_stopping = true;
    if (m_helper.state() != QProcess::NotRunning) {
        m_helper.kill();
        m_helper.waitForFinished(1000);
    }
    m_input.clear();
    m_invite.clear();
    m_verification.clear();
    m_approved = false;
    m_stopping = false;
}

void RakshakRelay::start(const QString &op, const QString &code)
{
    stop();
    updateState(QStringLiteral("connecting"));
    connectClipboard();
    m_helper.start(QCoreApplication::applicationDirPath() + QStringLiteral("/rakshak-relay"), {QStringLiteral("client")});
    send({{QStringLiteral("op"), op}, {QStringLiteral("url"), m_server}, {QStringLiteral("code"), code}, {QStringLiteral("role"), m_role}});
}

void RakshakRelay::action(const QString &op, const QString &value, const QString &code)
{
    if (op == QStringLiteral("offlineText") || op == QStringLiteral("clearQueuedText")) {
        const bool enabled = value == QStringLiteral("true");
        if (op == QStringLiteral("offlineText")) {
            m_settings.setValue(QStringLiteral("offlineText"), enabled);
        }
        if (!enabled) {
            m_queueError = QFile::exists(queuePath()) && !QFile::remove(queuePath());
        }
        refreshQueue();
        Q_EMIT statusChanged();
    } else if (op == QStringLiteral("sendQueuedText") || op == QStringLiteral("copyQueuedText")) {
        refreshQueue();
        if (!m_queuedText.isEmpty() && op == QStringLiteral("copyQueuedText")) {
            ClipboardListener::instance()->setText(m_queuedText);
        } else if (!m_queuedText.isEmpty() && m_state == QStringLiteral("connected") && KdeConnectConfig::instance().clipboardEnabled()
                   && m_helper.bytesToWrite() <= MaxIPCBytes) {
            sendText(m_queuedText);
        }
    } else if (op == QStringLiteral("screenshots")) {
        m_settings.setValue(QStringLiteral("screenshots"), value == QStringLiteral("true"));
        syncScreenshots();
        Q_EMIT statusChanged();
    } else if (op == QStringLiteral("copyInvite")) {
        if (!m_invite.isEmpty()) {
            rakshakCopyConcealed(m_invite);
        }
    } else if (op == QStringLiteral("approve")) {
        if (m_state == QStringLiteral("verify") && !m_approved && !m_verification.isEmpty() && value == m_verification) {
            m_approved = true;
            send({{QStringLiteral("op"), op}, {QStringLiteral("code"), m_verification}});
            Q_EMIT statusChanged();
        }
    } else if (op == QStringLiteral("disconnect") || op == QStringLiteral("forget")) {
        stop();
        m_settings.setValue(QStringLiteral("enabled"), false);
        if (op == QStringLiteral("forget")) {
            if (!RakshakKeychain::remove(keychainAccount())) {
                updateState(QStringLiteral("keychainError"));
                return;
            }
            m_settings.setValue(QStringLiteral("paired"), false);
            m_queueError = QFile::exists(queuePath()) && !QFile::remove(queuePath());
            m_pairKey.clear();
            m_queuedText.clear();
        }
        updateState(QStringLiteral("off"));
    } else if (op == QStringLiteral("host") || op == QStringLiteral("join")) {
        if (m_settings.value(QStringLiteral("paired")).toBool() || m_helper.state() != QProcess::NotRunning) {
            return;
        }
        QUrl url(value.trimmed(), QUrl::StrictMode);
        if (url.scheme() == QStringLiteral("https")) {
            url.setScheme(QStringLiteral("wss"));
        }
        if (!url.isValid() || url.scheme() != QStringLiteral("wss") || url.host().isEmpty() || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment()) {
            updateState(QStringLiteral("invalidServer"));
            return;
        }
        m_server = url.toString(QUrl::FullyEncoded);
        m_settings.setValue(QStringLiteral("server"), m_server);
        start(op, code.trimmed());
    } else if (op == QStringLiteral("resume") && m_settings.value(QStringLiteral("paired")).toBool()) {
        QByteArray key;
        if (RakshakKeychain::read(keychainAccount(), key) != RakshakKeychain::ReadResult::Found) {
            updateState(QStringLiteral("keychainError"));
            return;
        }
        m_pairKey = key;
        refreshQueue();
        m_role = m_settings.value(QStringLiteral("role")).toInt();
        m_settings.setValue(QStringLiteral("enabled"), true);
        start(op, QString::fromLatin1(key));
    }
}

void RakshakRelay::send(const QJsonObject &message)
{
    const auto bytes = QJsonDocument(message).toJson(QJsonDocument::Compact);
    m_helper.write(bytes + '\n');
}

void RakshakRelay::receive()
{
    m_input += m_helper.readAllStandardOutput();
    qsizetype newline;
    while ((newline = m_input.indexOf('\n')) >= 0) {
        const QByteArray line = m_input.left(newline);
        m_input.remove(0, newline + 1);
        const auto message = QJsonDocument::fromJson(line).object();
        const auto op = message.value(QStringLiteral("op")).toString();
        const auto code = message.value(QStringLiteral("code")).toString();
        if (op == QStringLiteral("invite")) {
            m_invite = code;
            Q_EMIT statusChanged();
        } else if (op == QStringLiteral("verify")) {
            m_verification = code;
            updateState(QStringLiteral("verify"));
        } else if (op == QStringLiteral("paired")) {
            m_invite.clear();
            if (!RakshakKeychain::store(keychainAccount(), code.toLatin1())) {
                stop();
                updateState(QStringLiteral("keychainError"));
                return;
            }
            m_pairKey = code.toLatin1();
            refreshQueue();
            m_settings.setValue(QStringLiteral("paired"), true);
            m_settings.setValue(QStringLiteral("enabled"), true);
            m_settings.setValue(QStringLiteral("role"), message.value(QStringLiteral("role")).toInt());
            updateState(QStringLiteral("connecting"));
        } else if (op == QStringLiteral("status")) {
            updateState(message.value(QStringLiteral("state")).toString());
        } else if (op == QStringLiteral("clipboard") && m_state == QStringLiteral("connected") && KdeConnectConfig::instance().clipboardEnabled()) {
            const auto data = message.value(QStringLiteral("data")).toString();
            const auto kind = message.value(QStringLiteral("kind")).toString();
            if (kind == QStringLiteral("text")) {
                ClipboardListener::instance()->setText(data);
            } else if (kind == QStringLiteral("image")) {
                const auto bytes = QByteArray::fromBase64(data.toLatin1(), QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
                QBuffer buffer;
                buffer.setData(bytes);
                buffer.open(QIODevice::ReadOnly);
                const auto image = ClipboardListener::readImage(&buffer);
                if (!image.isNull()) {
                    ClipboardListener::instance()->setImage(image);
                }
            }
        }
    }
    if (m_input.size() > MaxIPCBytes) {
        stop();
        updateState(QStringLiteral("error"));
    }
}

void RakshakRelay::syncScreenshots()
{
    m_seenScreenshots.clear();
    m_screenshotTimer.stop();
    if (m_settings.value(QStringLiteral("screenshots")).toBool()) {
        m_screenshotDir = rakshakScreenshotDirectory();
        m_screenshotStart = QDateTime::currentDateTime();
        m_screenshotTimer.start();
    }
}

void RakshakRelay::scanScreenshots()
{
    const auto now = QDateTime::currentDateTime();
    const auto recent = now.addSecs(-15);
    for (auto it = m_seenScreenshots.begin(); it != m_seenScreenshots.end();) {
        if (it.value() < recent) {
            it = m_seenScreenshots.erase(it);
        } else {
            ++it;
        }
    }
    const auto entries = QDir(m_screenshotDir).entryInfoList({QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
                                                              QStringLiteral("*.tiff"), QStringLiteral("*.heic")},
                                                             QDir::Files | QDir::NoSymLinks, QDir::Time);
    for (const QFileInfo &file : entries) {
        if (file.lastModified() < recent) {
            break;
        }
        const QString path = file.absoluteFilePath();
        if (file.birthTime() < m_screenshotStart || file.lastModified().msecsTo(now) < 750 || m_seenScreenshots.contains(path)
            || !rakshakIsScreenshot(path)) {
            continue;
        }
        const QImage image = ClipboardListener::readImage(path, MaxImageBytes);
        if (!image.isNull()) {
            m_seenScreenshots.insert(path, file.lastModified());
            if (KdeConnectConfig::instance().clipboardEnabled()) {
                ClipboardListener::instance()->shareImage(image);
            }
        }
    }
}
