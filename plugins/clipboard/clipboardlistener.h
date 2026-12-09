/**
 * SPDX-FileCopyrightText: 2016 Albert Vaca <albertvaka@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#pragma once

#include <KJob>
#include <QClipboard>
#include <QObject>
#include <QPointer>
#include <QVariant>

#ifdef Q_OS_MAC
#include <QTimer>
#include "kdeconnectcore_export.h"
#define CLIPBOARD_LISTENER_EXPORT KDECONNECTCORE_EXPORT
#else
#define CLIPBOARD_LISTENER_EXPORT
#endif

class QImage;
class QIODevice;
class QMimeData;

class KSystemClipboard;

/**
 * Wrapper around QClipboard, which emits clipboardChanged only when it really changed
 */

class CLIPBOARD_LISTENER_EXPORT ClipboardListener : public QObject
{
    Q_OBJECT

public:
    enum ClipboardContentType {
        ClipboardContentTypeUnknown = 0,
        ClipboardContentTypePassword = 1,
        ClipboardContentTypeFile = 2
    };

protected:
    ClipboardListener();
    void refreshContent(const QVariant &content, ClipboardContentType contentType);
    QVariant m_currentContent;
    ClipboardContentType m_currentContentType = ClipboardContentTypeUnknown;

private:
    qint64 m_updateTimestamp = 0;
    bool m_localContent = false;
    bool m_settingPasteboard = false;
    void setRemoteMimeData(QMimeData *mime);

public:
    static ClipboardListener *instance();

    void setText(const QString &content);
    bool setFile(const KJob *job, bool image);
    void setImage(const QImage &image);
    void shareImage(const QImage &image);
    static QImage readImage(QIODevice *device);
    static QImage readImage(const QString &path, qint64 maxBytes);
    static constexpr qint64 MaxImagePixels = 24000000;

    QVariant currentContent();
    ClipboardContentType currentContentType();
    qint64 updateTimestamp();
    bool hasLocalContent() const { return m_localContent; }

Q_SIGNALS:
    void clipboardChanged(const QVariant &content, ClipboardContentType contentType);

private:
    void updateClipboard(QClipboard::Mode mode);

#ifdef Q_OS_MAC
    QTimer m_clipboardMonitorTimer;
    long m_changeCount = -1;
#endif
    KSystemClipboard *clipboard;
};
