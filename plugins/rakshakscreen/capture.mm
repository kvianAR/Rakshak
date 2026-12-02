// SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL

#include "capture.h"

#include <QBuffer>
#include <QImage>
#include <algorithm>
#include <atomic>
#include <cmath>

#import <AppKit/AppKit.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

namespace
{
struct CaptureCallbacks {
    RakshakCapture::Frame frame;
    RakshakCapture::Failure failure;
    std::atomic_bool pending{false};
    std::atomic_bool stopped{true};
    std::atomic_int generation{0};

    CaptureCallbacks(const RakshakCapture::Frame &onFrame, const RakshakCapture::Failure &onFailure)
        : frame(onFrame)
        , failure(onFailure)
    {
    }
};

QList<CGDirectDisplayID> displayIds()
{
    CGDirectDisplayID display[32];
    uint32_t count = 0;
    if (CGGetOnlineDisplayList(32, display, &count) != kCGErrorSuccess) {
        return {};
    }
    QList<CGDirectDisplayID> ids;
    ids.append(CGMainDisplayID());
    for (uint32_t i = 0; i < count; ++i) {
        if (!ids.contains(display[i])) {
            ids.append(display[i]);
        }
    }
    return ids;
}
}

API_AVAILABLE(macos(12.3))
@interface RakshakStreamOutput : NSObject <SCStreamOutput, SCStreamDelegate>
{
@public
    std::shared_ptr<CaptureCallbacks> callbacks;
    int generation;
}
@end

@implementation RakshakStreamOutput
- (void)stream:(SCStream *)stream didOutputSampleBuffer:(CMSampleBufferRef)sample ofType:(SCStreamOutputType)type
{
    if (type != SCStreamOutputTypeScreen || callbacks->stopped || callbacks->generation != generation || callbacks->pending.exchange(true)) {
        return;
    }
    const auto state = callbacks;
    CVImageBufferRef pixels = CMSampleBufferGetImageBuffer(sample);
    if (!pixels || CVPixelBufferLockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) {
        state->pending = false;
        return;
    }

    const QImage image(static_cast<const uchar *>(CVPixelBufferGetBaseAddress(pixels)),
                       int(CVPixelBufferGetWidth(pixels)),
                       int(CVPixelBufferGetHeight(pixels)),
                       qsizetype(CVPixelBufferGetBytesPerRow(pixels)),
                       QImage::Format_RGB32);
    QByteArray encoded;
    QBuffer buffer(&encoded);
    buffer.open(QIODevice::WriteOnly);
    const bool saved = image.save(&buffer, "JPEG", 55);
    CVPixelBufferUnlockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);

    if (!saved || encoded.size() > 512 * 1024 || state->stopped) {
        state->pending = false;
        return;
    }
    const int expected = generation;
    dispatch_async(dispatch_get_main_queue(), ^{
        state->pending = false;
        if (!state->stopped && state->generation == expected) {
            state->frame(encoded);
        }
    });
}

- (void)stream:(SCStream *)stream didStopWithError:(NSError *)error
{
    const auto state = callbacks;
    const int expected = generation;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (!state->stopped && state->generation == expected) {
            state->failure();
        }
    });
}
@end

struct RakshakCapture::Private {
    std::shared_ptr<CaptureCallbacks> callbacks;
    __strong id stream;
    __strong id output;
    dispatch_queue_t queue = dispatch_queue_create("org.kde.kdeconnect.rakshak.capture", DISPATCH_QUEUE_SERIAL);
};

RakshakCapture::RakshakCapture(const Frame &frame, const Failure &failure)
    : d(std::make_unique<Private>())
{
    d->callbacks = std::make_shared<CaptureCallbacks>(frame, failure);
}

RakshakCapture::~RakshakCapture()
{
    stop();
}

bool RakshakCapture::permission()
{
    if (@available(macOS 12.3, *)) {
        return CGPreflightScreenCaptureAccess();
    }
    return false;
}

void RakshakCapture::requestPermission()
{
    if (@available(macOS 12.3, *)) {
        CGRequestScreenCaptureAccess();
    }
}

QStringList RakshakCapture::displayNames()
{
    QStringList names;
    for (const auto id : displayIds()) {
        names.append(QStringLiteral("%1 × %2").arg(CGDisplayPixelsWide(id)).arg(CGDisplayPixelsHigh(id)));
    }
    return names;
}

void RakshakCapture::start(int displayIndex, int height, int fps)
{
    stop();
    if (@available(macOS 12.3, *)) {
        const auto ids = displayIds();
        if (!permission() || displayIndex < 0 || displayIndex >= ids.size()) {
            d->callbacks->failure();
            return;
        }
        const auto callbacks = d->callbacks;
        callbacks->stopped = false;
        const auto generation = ++callbacks->generation;
        const auto requested = ids.at(displayIndex);
        [SCShareableContent getShareableContentExcludingDesktopWindows:NO
                                                   onScreenWindowsOnly:YES
                                                     completionHandler:^(SCShareableContent *content, NSError *) {
            if (callbacks->stopped || callbacks->generation != generation) {
                return;
            }
            SCDisplay *selected = nil;
            for (SCDisplay *display in content.displays) {
                if (display.displayID == requested) {
                    selected = display;
                    break;
                }
            }
            dispatch_async(dispatch_get_main_queue(), ^{
                if (callbacks->stopped || callbacks->generation != generation) {
                    return;
                }
                if (!selected || !selected.width || !selected.height) {
                    callbacks->failure();
                    return;
                }
                SCContentFilter *filter = [[SCContentFilter alloc] initWithDisplay:selected excludingWindows:@[]];
                SCStreamConfiguration *config = [SCStreamConfiguration new];
                const auto scale = std::min({1.0, double(height) / selected.height, 1920.0 / selected.width});
                config.width = qMax(2, int(selected.width * scale));
                config.height = qMax(2, int(selected.height * scale));
                config.minimumFrameInterval = CMTimeMake(1, fps);
                config.pixelFormat = kCVPixelFormatType_32BGRA;
                config.queueDepth = 3;
                config.showsCursor = YES;

                RakshakStreamOutput *output = [RakshakStreamOutput new];
                output->callbacks = callbacks;
                output->generation = generation;
                SCStream *stream = [[SCStream alloc] initWithFilter:filter configuration:config delegate:output];
                NSError *error = nil;
                if (![stream addStreamOutput:output type:SCStreamOutputTypeScreen sampleHandlerQueue:d->queue error:&error]) {
                    callbacks->failure();
                    return;
                }
                d->output = output;
                d->stream = stream;
                [stream startCaptureWithCompletionHandler:^(NSError *error) {
                    if (error) {
                        [output stream:stream didStopWithError:error];
                    }
                }];
            });
        }];
    } else {
        d->callbacks->failure();
    }
}

void RakshakCapture::stop()
{
    d->callbacks->stopped = true;
    ++d->callbacks->generation;
    if (@available(macOS 12.3, *)) {
        SCStream *stream = d->stream;
        if (stream) {
            [stream removeStreamOutput:(id<SCStreamOutput>)d->output type:SCStreamOutputTypeScreen error:nullptr];
            [stream stopCaptureWithCompletionHandler:nil];
        }
    }
    dispatch_sync(d->queue, ^{});
    d->stream = nil;
    d->output = nil;
}
