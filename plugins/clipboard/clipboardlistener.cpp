/**
 * SPDX-FileCopyrightText: 2016 Albert Vaca <albertvaka@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "clipboardlistener.h"
#include "filetransferjob.h"
#include <QLoggingCategory>

#include <KSystemClipboard>

#include <QDateTime>
#include <QImage>
#include <QMimeData>
#include <QPixmap>
#include <QStringLiteral>
#include <QUrl>
#include <QVariant>
#include <QImageReader>
#include <QtCore>
#include <QtWidgets/qapplication.h>

Q_STATIC_LOGGING_CATEGORY(CLIPBOARD_LISTENER_LOG, "kdeconnect.plugin.clipboard")

#ifdef Q_OS_MAC
long rakshakPasteboardChangeCount();
bool rakshakPasteboardIsSensitive();
#endif

QVariant ClipboardListener::currentContent()
{
    return m_currentContent;
}

ClipboardListener::ClipboardContentType ClipboardListener::currentContentType()
{
    return m_currentContentType;
}

qint64 ClipboardListener::updateTimestamp()
{
    return m_updateTimestamp;
}

ClipboardListener *ClipboardListener::instance()
{
    static ClipboardListener *me = nullptr;
    if (!me) {
        me = new ClipboardListener();
    }
    return me;
}

void ClipboardListener::refreshContent(const QVariant &content, ClipboardListener::ClipboardContentType contentType)
{
    m_updateTimestamp = QDateTime::currentMSecsSinceEpoch();
    m_localContent = true;
    m_currentContent = content;
    m_currentContentType = contentType;
}

ClipboardListener::ClipboardListener()
    : clipboard(KSystemClipboard::instance())
{
#ifdef Q_OS_MAC
    connect(&m_clipboardMonitorTimer, &QTimer::timeout, this, [this]() {
        updateClipboard(QClipboard::Clipboard);
    });
    // Capture the existing clipboard before relay and plugin observers subscribe.
    updateClipboard(QClipboard::Clipboard);
    m_clipboardMonitorTimer.setTimerType(Qt::CoarseTimer);
    m_clipboardMonitorTimer.start(300);
#endif
    connect(clipboard, &KSystemClipboard::changed, this, &ClipboardListener::updateClipboard);
}

void ClipboardListener::updateClipboard(QClipboard::Mode mode)
{
    if (mode != QClipboard::Clipboard || m_settingPasteboard) {
        return;
    }

#ifdef Q_OS_MAC
    const auto changeCount = rakshakPasteboardChangeCount();
    if (changeCount == m_changeCount) {
        return;
    }
    m_changeCount = changeCount;
    if (rakshakPasteboardIsSensitive()) {
        refreshContent({}, ClipboardContentTypePassword);
        m_localContent = false;
        return;
    }
#endif

    const QMimeData *currentMime = clipboard->mimeData(mode);
    ClipboardContentType contentType = ClipboardContentTypeUnknown;
    if (currentMime && currentMime->data(QStringLiteral("x-kde-passwordManagerHint")) == QByteArrayLiteral("secret")) {
        contentType = ClipboardContentTypePassword;
    }

    if (contentType == ClipboardContentTypeUnknown && currentMime && currentMime->hasUrls() && !currentMime->urls().isEmpty()
        && currentMime->urls().first().isLocalFile()) {
        const QList<QUrl> &urls = currentMime->urls();
        // Even though the mime data announces URLs, fetching them might still fail.
        if (urls.isEmpty()) {
            return;
        }

        const QUrl url = urls.first();
        if (url == m_currentContent) {
            return;
        }

        refreshContent(url, ClipboardListener::ClipboardContentTypeFile);
        Q_EMIT clipboardChanged(url, ClipboardListener::ClipboardContentTypeFile);
    } else if (contentType == ClipboardContentTypeUnknown && currentMime && currentMime->hasImage()) {
        const QImage imageData = qvariant_cast<QImage>(currentMime->imageData());

        if (imageData == m_currentContent) {
            return;
        }

        refreshContent(imageData, ClipboardListener::ClipboardContentTypeFile);
        Q_EMIT clipboardChanged(imageData, ClipboardListener::ClipboardContentTypeFile);
    } else {
        const QString content = clipboard->text(QClipboard::Clipboard);
        if (content == m_currentContent && contentType == m_currentContentType) {
            return;
        }

        refreshContent(content, contentType);
        if (!content.isEmpty()) {
            Q_EMIT clipboardChanged(content, contentType);
        }
    }
}

void ClipboardListener::setText(const QString &content)
{
    if (m_currentContentType == ClipboardContentTypeUnknown && m_currentContent == content) {
        return;
    }
    refreshContent(content, ClipboardListener::ClipboardContentTypeUnknown);
    m_localContent = false;
    auto mime = new QMimeData;
    mime->setText(content);
    setRemoteMimeData(mime);
}

void ClipboardListener::setRemoteMimeData(QMimeData *mime)
{
    const QScopedValueRollback guard(m_settingPasteboard, true);
    clipboard->setMimeData(mime, QClipboard::Clipboard);
#ifdef Q_OS_MAC
    m_changeCount = rakshakPasteboardChangeCount();
#endif
}

QImage ClipboardListener::readImage(QIODevice *device)
{
    QImageReader reader(device);
    const QSize size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > MaxImagePixels) {
        return {};
    }
    return reader.read();
}

QImage ClipboardListener::readImage(const QString &path, qint64 maxBytes)
{
    QFile file(path);
    if (path.isEmpty() || !QFileInfo(file).isFile() || file.size() > maxBytes || !file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return readImage(&file);
}

void ClipboardListener::setImage(const QImage &image)
{
    refreshContent(image, ClipboardContentTypeFile);
    m_localContent = false;
    auto *mime = new QMimeData;
    mime->setImageData(image);
    setRemoteMimeData(mime);
}

void ClipboardListener::shareImage(const QImage &image)
{
    Q_EMIT clipboardChanged(image, ClipboardContentTypeFile);
}

bool ClipboardListener::setFile(const KJob *job, bool image)
{
    const auto *ftjob = qobject_cast<const FileTransferJob *>(job);
    if (ftjob && !job->error()) {
        QUrl url = ftjob->destination();

        if (url.isEmpty()) {
            qCDebug(CLIPBOARD_LISTENER_LOG) << "Could not open the image for clipboard";
            return false;
        }

        if (image) {
            const auto decoded = readImage(url.toLocalFile(), 50 * 1024 * 1024);
            if (!decoded.isNull()) {
                setImage(decoded);
                return false;
            }
        }

        refreshContent(url, ClipboardContentType::ClipboardContentTypeFile);
        m_localContent = false;

        auto mime = new QMimeData;
        mime->setUrls({url});
        setRemoteMimeData(mime);
        return true;
    }
    qCDebug(CLIPBOARD_LISTENER_LOG) << "Could not receive the file for clipboard";
    return false;
}

#include "moc_clipboardlistener.cpp"
