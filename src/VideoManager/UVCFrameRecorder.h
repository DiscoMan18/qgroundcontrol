/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#pragma once

#include <QtCore/QObject>
#include <QtCore/QAtomicInteger>
#include <QtCore/QElapsedTimer>
#include <QtCore/QThread>
#include <QtCore/QLoggingCategory>
#include <QtMultimedia/QMediaCaptureSession>
#include <QtMultimedia/QMediaFormat>
#include <QtMultimedia/QMediaRecorder>
#include <QtMultimedia/QVideoFrameInput>

#ifdef Q_OS_ANDROID
#include "AndroidVideoEncoder.h"
#endif

class QVideoSink;

Q_DECLARE_LOGGING_CATEGORY(UVCFrameRecorderLog)

/// AX12: records UVC/HDMI-in video by pulling the already-decoded preview frames out of the
/// on-screen VideoOutput's QVideoSink and pushing them into a completely separate capture
/// session via QVideoFrameInput (new in Qt 6.8). This exists because attaching a
/// QMediaRecorder directly to the Camera in the preview CaptureSession consistently fails
/// with "Could not initialize encoder" on this device, even with a fully valid, explicitly
/// set cameraFormat - the HDMI-in camera HAL evidently doesn't support the Camera2 recording
/// use-case at all. Pulling frames from the preview sidesteps the camera entirely: whatever
/// is being displayed can be encoded, no second camera stream required.
class UVCFrameRecorder : public QObject
{
    Q_OBJECT

public:
    explicit UVCFrameRecorder(QObject *parent = nullptr);
    virtual ~UVCFrameRecorder();

    bool isRecording() const;

    /// Begin recording frames arriving at sourceSink into filePath. rotationDegrees applies
    /// the same rotation the preview uses (VideoSettings::uvcVideoRotation) to the recorded
    /// frames, which arrive unrotated from the camera. No-op if already recording.
    void start(QVideoSink *sourceSink, const QString &filePath, int rotationDegrees);

    /// Stop recording and finalize the file. No-op if not recording.
    void stop();

signals:
    void recordingActiveChanged(bool active);
    void errorOccurred(const QString &errorString);

private slots:
    void _onSourceFrameChanged();

private:
    QString _encodeCapabilitiesReport();

    /// Does the expensive per-frame work (GPU->CPU copy, rotation, encoder submission) on
    /// _workerThread, keeping it off the UI thread. See _onSourceFrameChanged().
    void _processFrame(const QVideoFrame &frame, qint64 timestampUs);

    QMediaCaptureSession _session;
    QMediaRecorder _recorder;
    QVideoFrameInput _frameInput;
    QVideoSink *_sourceSink = nullptr;
    QElapsedTimer _elapsedTimer;    ///< Kept for diagnostics; no longer the source of frame timestamps
    qint64 _frameIndex = 0;         ///< Frame counter driving constant-rate timestamps

    /// Must match the encoder's configured KEY_FRAME_RATE (see QGCVideoEncoder.java) - the two
    /// disagreeing is what produced the unplayable variable-frame-rate files.
    static constexpr int kRecordingFrameRate = 30;
    int _rotationDegrees = 0;       ///< Rotation applied to recorded frames, matching the preview

#ifdef Q_OS_ANDROID
    // AX12: on Android everything goes through the platform's hardware H.264 encoder
    // (MediaCodec) - see AndroidVideoEncoder. The QMediaRecorder members above are unused
    // there; they remain as the fallback path for desktop builds.
    AndroidVideoEncoder _hwEncoder;
    int _frameWidth = 0;
    int _frameHeight = 0;
    QString _pendingFilePath;   ///< Encoder starts on the first frame, once dimensions are known
#endif

    QThread _workerThread;                  ///< Frame processing runs here, never on the UI thread
    QObject *_worker = nullptr;             ///< Lives on _workerThread; owns the queued frame jobs
    QAtomicInteger<int> _frameInFlight = 0; ///< 1 while the worker is busy; new frames dropped meanwhile
};
