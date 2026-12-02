// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
#pragma once

#include <QByteArray>
#include <QStringList>
#include <functional>
#include <memory>

class RakshakCapture
{
public:
    using Frame = std::function<void(const QByteArray &)>;
    using Failure = std::function<void()>;

    RakshakCapture(const Frame &frame, const Failure &failure);
    ~RakshakCapture();

    static bool permission();
    static void requestPermission();
    static QStringList displayNames();

    void start(int displayIndex, int height, int fps);
    void stop();

private:
    struct Private;
    std::unique_ptr<Private> d;
};
