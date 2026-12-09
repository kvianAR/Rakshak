/**
 * SPDX-FileCopyrightText: 2013 Albert Vaca <albertvaka@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "clipboardplugin.h"

#include "clipboardlistener.h"
#include "core/daemon.h"
#include "core/kdeconnectconfig.h"
#include "core/filetransferjob.h"
#include "plugin_clipboard_debug.h"

#include <KPluginFactory>
#include <QBuffer>
#include <QDateTime>
#include <QEventLoop>
#include <QFileInfo>
#include <QImage>
#include <QMimeType>
#include <QObject>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariant>
#include <qloggingcategory.h>
#include <qstringliteral.h>
#include <qtypes.h>

static constexpr qsizetype ONE_MB = 1 * 1024u * 1024u;

K_PLUGIN_CLASS_WITH_JSON(ClipboardPlugin, "kdeconnect_clipboard.json")

ClipboardPlugin::ClipboardPlugin(QObject *parent, const QVariantList &args)
    : KdeConnectPlugin(parent, args)
{
    connect(ClipboardListener::instance(), &ClipboardListener::clipboardChanged, this, &ClipboardPlugin::clipboardChanged);
    connect(config(), &KdeConnectPluginConfig::configChanged, this, &ClipboardPlugin::configChanged);
    configChanged();
}

void ClipboardPlugin::connected()
{
    sendConnectPacket();
}

QString ClipboardPlugin::dbusPath() const
{
    return QLatin1String("/modules/kdeconnect/devices/%1/clipboard").arg(device()->id());
}

void ClipboardPlugin::clipboardChanged(const QVariant &content, ClipboardListener::ClipboardContentType contentType)
{
    if (!autoShare) {
        return;
    }

    if (contentType == ClipboardListener::ClipboardContentTypePassword) {
        if (!sharePasswords) {
            return;
        }
    }

    sendClipboard(content);
}

void ClipboardPlugin::configChanged()
{
    autoShare = config()->getBool(QStringLiteral("autoShare"), config()->getBool(QStringLiteral("sendUnknown"), true));
    sharePasswords = config()->getBool(QStringLiteral("sendPassword"), false);
    incomingEnabled = config()->getBool(QStringLiteral("incomingEnabled"), true);
    outgoingEnabled = config()->getBool(QStringLiteral("outgoingEnabled"), true);
    Q_EMIT autoShareDisabledChanged(isAutoShareDisabled());
}

bool ClipboardPlugin::isAutoShareDisabled()
{
    return !autoShare || !outgoingEnabled || !KdeConnectConfig::instance().clipboardEnabled();
}

void ClipboardPlugin::sendClipboard()
{
    QVariant content = ClipboardListener::instance()->currentContent();
    sendClipboard(content);
}

void ClipboardPlugin::sendClipboard(const QVariant &content)
{
    if (!outgoingEnabled || !KdeConnectConfig::instance().clipboardEnabled()) {
        return;
    }
    const auto type = ClipboardListener::instance()->currentContentType();
#ifdef Q_OS_MAC
    if (type == ClipboardListener::ClipboardContentTypePassword) {
#else
    if (type == ClipboardListener::ClipboardContentTypePassword && !sharePasswords) {
#endif
        return;
    }
    if (content.typeId() == QMetaType::QUrl) {
        NetworkPacket np{PACKET_TYPE_CLIPBOARD_FILE};

        QUrl url = content.toUrl();
        QSharedPointer<QFile> ioFile(new QFile(url.toLocalFile()));

        const qsizetype fileSize = ioFile->size();
        const qsizetype configSize = qBound(0, config()->getInt(QStringLiteral("maxClipboardFileSizeMB"), 50), 1024) * ONE_MB;

        qCDebug(KDECONNECT_PLUGIN_CLIPBOARD) << fileSize << " " << configSize;

        if (!QFileInfo(*ioFile).isFile()) {
            qCDebug(KDECONNECT_PLUGIN_CLIPBOARD) << "Clipboard item is not a local file";
            return;
        } else if (fileSize > configSize) {
            qCDebug(KDECONNECT_PLUGIN_CLIPBOARD) << "Clipboard file exceeds the configured size";
            return;
        } else {
            np.setPayload(ioFile, ioFile->size());
            np.set<QString>(QStringLiteral("filename"), url.fileName());
        }

        sendPacket(np);
    } else if (content.typeId() == QMetaType::QImage) {
        const QImage imageData = qvariant_cast<QImage>(content);
        QSharedPointer<QBuffer> buffer(new QBuffer());
        buffer->open(QIODevice::WriteOnly);

        const bool encoded = imageData.save(buffer.get(), CLIPBOARD_IMAGE_FORMAT, 100);
        buffer->close();
        if (encoded) {
            const qsizetype imageSize = buffer->size();
            const qsizetype configSize = qBound(0, config()->getInt(QStringLiteral("maxClipboardFileSizeMB"), 50), 1024) * ONE_MB;

            if (imageSize > configSize) {
                qCDebug(KDECONNECT_PLUGIN_CLIPBOARD) << "Image exceeds the max clipboard file size";
                return;
            }

            NetworkPacket np{PACKET_TYPE_CLIPBOARD_FILE};

            np.setPayload(buffer, buffer->size());
            np.set<QString>(QStringLiteral("filename"), QString::number(QDateTime::currentMSecsSinceEpoch()) + CLIPBOARD_IMAGE_EXTENSION);
            np.set(QStringLiteral("rakshakImage"), true);

            sendPacket(np);
        } else {
            qCDebug(KDECONNECT_PLUGIN_CLIPBOARD) << "Could not copy clipboard image";
        }
    } else {
        NetworkPacket np{PACKET_TYPE_CLIPBOARD};

        const QString contentStr = content.toString();
        if (contentStr.isEmpty() || contentStr.toUtf8().size() > ONE_MB) {
            return;
        }

        np.set(QStringLiteral("content"), contentStr);
        sendPacket(np);
    }
}

void ClipboardPlugin::sendConnectPacket()
{
    auto *listener = ClipboardListener::instance();
    if (isAutoShareDisabled() || !listener->hasLocalContent() || listener->currentContentType() != ClipboardListener::ClipboardContentTypeUnknown) {
        return;
    }
    const auto content = listener->currentContent().toString();
    if (content.isEmpty() || content.toUtf8().size() > ONE_MB) {
        return;
    }
    NetworkPacket np(PACKET_TYPE_CLIPBOARD_CONNECT,
                     {{QStringLiteral("content"), content}, {QStringLiteral("timestamp"), listener->updateTimestamp()}});
    sendPacket(np);
}

void ClipboardPlugin::receivePacket(const NetworkPacket &np)
{
    if (!incomingEnabled || !KdeConnectConfig::instance().clipboardEnabled()) {
        return;
    }
    if (np.type() == PACKET_TYPE_CLIPBOARD_FILE) {
        const int maxMb = qBound(0, config()->getInt(QStringLiteral("maxClipboardFileSizeMB"), 50), 1024);
        if (np.hasPayload() && np.payloadSize() > 0 && np.payloadSize() <= maxMb * ONE_MB && np.has(QStringLiteral("filename"))) {
            const auto tmpDir = QSharedPointer<QTemporaryDir>::create();
            if (!tmpDir->isValid()) {
                return;
            }
            const auto filename = np.get<QString>(QStringLiteral("filename"));
            const QString filePath = QDir::cleanPath(tmpDir->filePath(filename));
            if (!filePath.startsWith(tmpDir->path() + QStringLiteral("/"))) {
                qCWarning(KDECONNECT_PLUGIN_CLIPBOARD) << "Directory traversal detected";
                return;
            }
            const QUrl destination = QUrl::fromLocalFile(filePath);

            FileTransferJob *job = np.createPayloadTransferJob(destination);
            job->setProperty("destUrl", destination.toString());
            job->setProperty("immediateProgressReporting", true);

            connect(job, &KJob::result, this, [this, tmpDir, image = np.get<bool>(QStringLiteral("rakshakImage"))](KJob *job) {
                if (incomingEnabled && KdeConnectConfig::instance().clipboardEnabled() && ClipboardListener::instance()->setFile(job, image)) {
                    // A file URL on the clipboard still needs its downloaded file.
                    tmpDir->setAutoRemove(false);
                }
            });

            job->start();
        } else {
            qCWarning(KDECONNECT_PLUGIN_CLIPBOARD) << "Ignoring file without payload or filename";
        }

        return;
    }

    const auto field = np.body().value(QStringLiteral("content"));
    if (field.typeId() != QMetaType::QString || field.toString().toUtf8().size() > ONE_MB) {
        return;
    }
    const QString content = field.toString();
    if (np.type() == PACKET_TYPE_CLIPBOARD) {
        ClipboardListener::instance()->setText(content);
    } else if (np.type() == PACKET_TYPE_CLIPBOARD_CONNECT) {
        qint64 packetTime = np.get<qint64>(QStringLiteral("timestamp"));
        // If the packetTime is 0, it means the timestamp is unknown (so do nothing).
        if (packetTime <= ClipboardListener::instance()->updateTimestamp() || packetTime > QDateTime::currentMSecsSinceEpoch() + 60000) {
            qCWarning(KDECONNECT_PLUGIN_CLIPBOARD) << "Ignoring clipboard without timestamp";
            return;
        }

        if (np.has(QStringLiteral("content"))) {
            ClipboardListener::instance()->setText(content);
        }
    }
}

#include "clipboardplugin.moc"
#include "moc_clipboardplugin.cpp"
