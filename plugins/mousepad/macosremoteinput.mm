/**
 * SPDX-FileCopyrightText: 2019 Weixuan XIAO <veyx.shaw@gmail.com>
 *
 * SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
 */

#include "macosremoteinput.h"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>

#include <cmath>

#import <AppKit/AppKit.h>

#include <CoreGraphics/CGEvent.h>
#include <Carbon/Carbon.h>
#include <ApplicationServices/ApplicationServices.h>

static constexpr CGKeyCode SpecialKeysMap[] = {
    0,                  // Invalid
    kVK_Delete,         // 1
    kVK_Tab,            // 2
    kVK_Return,         // 3
    kVK_LeftArrow,      // 4
    kVK_UpArrow,        // 5
    kVK_RightArrow,     // 6
    kVK_DownArrow,      // 7
    kVK_PageUp,         // 8
    kVK_PageDown,       // 9
    kVK_Home,           // 10
    kVK_End,            // 11
    kVK_Return,         // 12
    kVK_ForwardDelete,  // 13
    kVK_Escape,         // 14
    0,                  // 15
    0,                  // 16
    kVK_Control,        // 17
    kVK_Option,         // 18
    kVK_Shift,          // 19
    kVK_Command,        // 20
    kVK_F1,             // 21
    kVK_F2,             // 22
    kVK_F3,             // 23
    kVK_F4,             // 24
    kVK_F5,             // 25
    kVK_F6,             // 26
    kVK_F7,             // 27
    kVK_F8,             // 28
    kVK_F9,             // 29
    kVK_F10,            // 30
    kVK_F11,            // 31
    kVK_F12,            // 32
};

namespace
{
void post(CGEventRef event)
{
    if (event) {
        CGEventPost(kCGHIDEventTap, event);
        CFRelease(event);
    }
}

void mouseEvent(CGEventType type, CGMouseButton button, const QPoint &position, int count = 1)
{
    CGEventRef event = CGEventCreateMouseEvent(nullptr, type, CGPointMake(position.x(), position.y()), button);
    if (event) {
        CGEventSetIntegerValueField(event, kCGMouseEventClickState, count);
        post(event);
    }
}

int shortcutKeyCode(const QString &key)
{
    static constexpr CGKeyCode letters[] = {
        kVK_ANSI_A, kVK_ANSI_B, kVK_ANSI_C, kVK_ANSI_D, kVK_ANSI_E, kVK_ANSI_F, kVK_ANSI_G, kVK_ANSI_H, kVK_ANSI_I, kVK_ANSI_J, kVK_ANSI_K, kVK_ANSI_L,
        kVK_ANSI_M, kVK_ANSI_N, kVK_ANSI_O, kVK_ANSI_P, kVK_ANSI_Q, kVK_ANSI_R, kVK_ANSI_S, kVK_ANSI_T, kVK_ANSI_U, kVK_ANSI_V, kVK_ANSI_W, kVK_ANSI_X,
        kVK_ANSI_Y, kVK_ANSI_Z,
    };
    static constexpr CGKeyCode digits[] = {
        kVK_ANSI_0, kVK_ANSI_1, kVK_ANSI_2, kVK_ANSI_3, kVK_ANSI_4, kVK_ANSI_5, kVK_ANSI_6, kVK_ANSI_7, kVK_ANSI_8, kVK_ANSI_9,
    };
    if (key.length() != 1) {
        return -1;
    }
    const auto c = key.front().toLower().unicode();
    if (c >= 'a' && c <= 'z') {
        return letters[c - 'a'];
    }
    if (c >= '0' && c <= '9') {
        return digits[c - '0'];
    }
    return -1;
}

bool keyboardEvent(const NetworkPacket &np)
{
    const int special = np.get<int>(QStringLiteral("specialKey"));
    const QString key = np.get<QString>(QStringLiteral("key"));
    if (key.size() > 64 || special < 0 || special >= int(std::size(SpecialKeysMap)) || (special == 0 && key.isEmpty())) {
        return false;
    }
    CGEventFlags flags = 0;
    if (np.get<bool>(QStringLiteral("ctrl"))) {
        flags |= kCGEventFlagMaskControl;
    }
    if (np.get<bool>(QStringLiteral("alt"))) {
        flags |= kCGEventFlagMaskAlternate;
    }
    if (np.get<bool>(QStringLiteral("shift"))) {
        flags |= kCGEventFlagMaskShift;
    }
    if (np.get<bool>(QStringLiteral("super"))) {
        flags |= kCGEventFlagMaskCommand;
    }
    const int shortcut = shortcutKeyCode(key);
    const bool physicalKey = special || (shortcut >= 0 && (flags & (kCGEventFlagMaskCommand | kCGEventFlagMaskControl | kCGEventFlagMaskAlternate)));
    const CGKeyCode code = special ? SpecialKeysMap[special] : physicalKey ? CGKeyCode(shortcut) : 0;
    if (special && !code) {
        return false;
    }
    CGEventRef down = CGEventCreateKeyboardEvent(nullptr, code, true);
    CGEventRef up = CGEventCreateKeyboardEvent(nullptr, code, false);
    if (!down || !up) {
        if (down) {
            CFRelease(down);
        }
        if (up) {
            CFRelease(up);
        }
        return false;
    }
    if (!physicalKey) {
        CGEventKeyboardSetUnicodeString(down, key.size(), key.utf16());
        CGEventKeyboardSetUnicodeString(up, key.size(), key.utf16());
    }
    CGEventSetFlags(down, flags);
    CGEventSetFlags(up, flags);
    post(down);
    post(up);
    return true;
}
}

MacOSRemoteInput::MacOSRemoteInput(QObject *parent)
    : AbstractRemoteInput(parent)
{
}

void MacOSRemoteInput::requestAccessibility()
{
    NSDictionary *options = @{(__bridge NSString *)kAXTrustedCheckOptionPrompt: @YES};
    AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)options);
}

bool MacOSRemoteInput::hasKeyboardSupport()
{
    return AXIsProcessTrusted();
}

void MacOSRemoteInput::releaseMouse()
{
    if (m_leftButtonPressed) {
        mouseEvent(kCGEventLeftMouseUp, kCGMouseButtonLeft, QCursor::pos());
        m_leftButtonPressed = false;
    }
}

bool MacOSRemoteInput::handlePacket(const NetworkPacket &np)
{
    if (!AXIsProcessTrusted()) {
        return false;
    }
    if (np.has(QStringLiteral("key")) || np.has(QStringLiteral("specialKey"))) {
        return keyboardEvent(np);
    }

    const QPoint pos = QCursor::pos();
    const auto set = [&np](const QString &key) { return np.get<bool>(key); };
    const double dx = np.get<double>(QStringLiteral("dx"));
    const double dy = np.get<double>(QStringLiteral("dy"));

    if (set(QStringLiteral("singlerelease"))) {
        releaseMouse();
    } else if (set(QStringLiteral("singlehold"))) {
        if (!m_leftButtonPressed) {
            mouseEvent(kCGEventLeftMouseDown, kCGMouseButtonLeft, pos);
            m_leftButtonPressed = true;
        }
    } else if (set(QStringLiteral("singleclick")) || set(QStringLiteral("doubleclick"))) {
        releaseMouse();
        const int clicks = set(QStringLiteral("doubleclick")) ? 2 : 1;
        for (int count = 1; count <= clicks; ++count) {
            mouseEvent(kCGEventLeftMouseDown, kCGMouseButtonLeft, pos, count);
            mouseEvent(kCGEventLeftMouseUp, kCGMouseButtonLeft, pos, count);
        }
    } else if (set(QStringLiteral("rightclick"))) {
        mouseEvent(kCGEventRightMouseDown, kCGMouseButtonRight, pos);
        mouseEvent(kCGEventRightMouseUp, kCGMouseButtonRight, pos);
    } else if (set(QStringLiteral("middleclick"))) {
        mouseEvent(kCGEventOtherMouseDown, kCGMouseButtonCenter, pos);
        mouseEvent(kCGEventOtherMouseUp, kCGMouseButtonCenter, pos);
    } else if (!std::isfinite(dx) || !std::isfinite(dy)) {
        return false;
    } else if (set(QStringLiteral("scroll"))) {
        post(CGEventCreateScrollWheelEvent(nullptr, kCGScrollEventUnitPixel, 2, int(qBound(-1200.0, dy, 1200.0)), int(qBound(-1200.0, dx, 1200.0))));
    } else if (dx || dy) {
        setMousePos(pos + QPoint(int(qBound(-3000.0, dx, 3000.0)), int(qBound(-3000.0, dy, 3000.0))));
    } else if (np.has(QStringLiteral("x")) && np.has(QStringLiteral("y"))) {
        const double x = np.get<double>(QStringLiteral("x"));
        const double y = np.get<double>(QStringLiteral("y"));
        if (!std::isfinite(x) || !std::isfinite(y) || std::abs(x) > 100000 || std::abs(y) > 100000) {
            return false;
        }
        setMousePos(QPoint(int(x), int(y)));
    } else {
        return false;
    }
    return true;
}

void MacOSRemoteInput::setMousePos(const QPoint &requested)
{
    QPoint pos = requested;
    if (!QGuiApplication::screenAt(pos)) {
        const auto *current = QGuiApplication::screenAt(QCursor::pos());
        if (!current) {
            return;
        }
        const QRect geometry = current->geometry();
        pos = QPoint(qBound(geometry.left(), pos.x(), geometry.right()), qBound(geometry.top(), pos.y(), geometry.bottom()));
    }
    if (m_leftButtonPressed) {
        mouseEvent(kCGEventLeftMouseDragged, kCGMouseButtonLeft, pos);
    } else {
        QCursor::setPos(pos);
    }
}

#include "moc_macosremoteinput.cpp"
