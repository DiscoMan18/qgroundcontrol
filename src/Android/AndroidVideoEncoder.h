/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#pragma once

#include <QtCore/QLoggingCategory>
#include <QtCore/QJniObject>
#include <QtCore/QString>

class QVideoFrame;

Q_DECLARE_LOGGING_CATEGORY(AndroidVideoEncoderLog)

/// AX12: thin C++ wrapper around the Java QGCVideoEncoder (android/src/.../QGCVideoEncoder.java),
/// which drives Android's MediaCodec directly.
///
/// This replaces the Qt Multimedia recording path entirely for UVC/HDMI-in sources, because:
///   - QMediaRecorder attached to the camera fails outright ("Could not initialize encoder" -
///     the HDMI-in camera HAL doesn't support the Camera2 recording use-case);
///   - Qt's FFmpeg backend fed from preview frames only worked with MotionJPEG, which has no
///     hardware encoder on Android and ran at single-digit FPS.
///
/// With MediaCodec, H.264 compression runs on the device's video hardware, and rotation becomes
/// free: it's written as an MP4 container orientation hint rather than being applied per-pixel.
///
/// Frames arrive from this device's camera already in YUV420P (Format_YUV420P / I420), exactly
/// what MediaCodec wants, so encodeFrame() copies planes straight through with no color
/// conversion and no GPU->CPU QImage round-trip.
class AndroidVideoEncoder
{
public:
    AndroidVideoEncoder() = default;
    ~AndroidVideoEncoder();

    /// Start encoding to filePath (must be a plain filesystem path, not a content:// URI).
    /// rotationDegrees (0/90/180/270) is applied at playback time via the container hint.
    bool start(int width, int height, int bitRate, int rotationDegrees, const QString &filePath);

    /// Encode a single frame. Must be YUV420P; anything else is rejected (see class docs).
    /// Called from the recorder's worker thread, never Qt's UI thread.
    void encodeFrame(const QVideoFrame &frame, qint64 presentationTimeUs);

    /// Flush, finalize the MP4 and release the encoder. Safe to call when not started.
    void stop();

    /// AX12 DIAGNOSTIC: the format MediaCodec ACTUALLY produced (profile/level/color format),
    /// which may differ from what we requested - KEY_PROFILE/KEY_LEVEL are only hints the codec
    /// is free to ignore. Must be read BEFORE stop(), which tears the Java object down.
    QString actualOutputFormat() const;

    bool isStarted() const { return _started; }

private:
    QJniObject _encoder;
    bool _started = false;
};
