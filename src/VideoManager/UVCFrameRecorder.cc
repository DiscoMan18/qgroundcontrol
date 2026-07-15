/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "UVCFrameRecorder.h"
#include "QGCLoggingCategory.h"

#include <QtCore/QUrl>
#include <QtCore/QMetaObject>
#include <QtGui/QImage>
#include <QtGui/QTransform>
#include <QtCore/QMetaObject>
#include <QtGui/QImage>
#include <QtMultimedia/QVideoFrame>
#include <QtMultimedia/QVideoSink>

QGC_LOGGING_CATEGORY(UVCFrameRecorderLog, "qgc.videomanager.uvcframerecorder")

UVCFrameRecorder::UVCFrameRecorder(QObject *parent)
    : QObject(parent)
{
    _session.setVideoFrameInput(&_frameInput);
    _session.setRecorder(&_recorder);

    _recorder.setQuality(QMediaRecorder::HighQuality);

    (void) connect(&_recorder, &QMediaRecorder::recorderStateChanged, this, [this](QMediaRecorder::RecorderState state) {
        emit recordingActiveChanged(state == QMediaRecorder::RecordingState);
    });

    (void) connect(&_recorder, &QMediaRecorder::errorOccurred, this, [this](QMediaRecorder::Error error, const QString &errorString) {
        qCWarning(UVCFrameRecorderLog) << "Recorder error:" << error << errorString;
        emit errorOccurred(QStringLiteral("frame-recorder error=%1\n%2\n\n%3")
                               .arg(int(error)).arg(errorString, _encodeCapabilitiesReport()));
    });

    // Frame processing must not run on the UI thread - see _onSourceFrameChanged().
    _worker = new QObject();
    _worker->moveToThread(&_workerThread);
    _workerThread.start();
}

UVCFrameRecorder::~UVCFrameRecorder()
{
    stop();
    _workerThread.quit();
    _workerThread.wait();
    delete _worker;
}

QString UVCFrameRecorder::_encodeCapabilitiesReport()
{
    // AX12 DIAGNOSTIC: what this Qt build/device combination actually supports for ENCODING.
    // Everything so far assumed H.264/MPEG4 encode support exists - that assumption has never
    // actually been verified, and a missing/broken encoder in the Qt FFmpeg backend would
    // produce exactly the persistent "Could not initialize encoder" we keep hitting.
    QString report;
    QMediaFormat probe;

    report += QStringLiteral("supported ENCODE file formats: ");
    const QList<QMediaFormat::FileFormat> fileFormats = probe.supportedFileFormats(QMediaFormat::Encode);
    for (const QMediaFormat::FileFormat fileFormat : fileFormats) {
        report += QMediaFormat::fileFormatName(fileFormat) + QStringLiteral(", ");
    }
    report += QStringLiteral("\nsupported ENCODE video codecs: ");
    const QList<QMediaFormat::VideoCodec> videoCodecs = probe.supportedVideoCodecs(QMediaFormat::Encode);
    for (const QMediaFormat::VideoCodec videoCodec : videoCodecs) {
        report += QMediaFormat::videoCodecName(videoCodec) + QStringLiteral(", ");
    }

    const QMediaFormat activeFormat = _recorder.mediaFormat();
    report += QStringLiteral("\nactive format: file=%1 video=%2")
                  .arg(QMediaFormat::fileFormatName(activeFormat.fileFormat()),
                       QMediaFormat::videoCodecName(activeFormat.videoCodec()));
    return report;
}

bool UVCFrameRecorder::isRecording() const
{
#ifdef Q_OS_ANDROID
    return _hwEncoder.isStarted();
#else
    return _recorder.recorderState() == QMediaRecorder::RecordingState;
#endif
}

void UVCFrameRecorder::start(QVideoSink *sourceSink, const QString &filePath, int rotationDegrees)
{
    if (isRecording()) {
        return;
    }
    if (!sourceSink) {
        emit errorOccurred(QStringLiteral("No source video sink available - is the video view active?"));
        return;
    }

#ifndef Q_OS_ANDROID
    // Desktop fallback path only - Android uses the hardware encoder below.
    QMediaFormat mediaFormat;
    mediaFormat.setFileFormat(QMediaFormat::AVI);
    mediaFormat.setVideoCodec(QMediaFormat::VideoCodec::MotionJPEG);
    _recorder.setMediaFormat(mediaFormat);
#endif

    _rotationDegrees = rotationDegrees;
    _elapsedTimer.start();
    _frameIndex = 0;
    _frameInFlight.storeRelease(0); // clear any stale flag from a previous session

    _sourceSink = sourceSink;

#ifdef Q_OS_ANDROID
    // The hardware encoder needs the frame size up front, but frames only start arriving after
    // we connect. Defer the actual encoder start to the first frame (see _processFrame), where
    // the real dimensions are known.
    _frameWidth = 0;
    _frameHeight = 0;
    _pendingFilePath = filePath;
    emit recordingActiveChanged(true); // hw encoder has no state signal of its own
#else
    _recorder.setOutputLocation(QUrl::fromLocalFile(filePath));
    _recorder.record();
#endif

    (void) connect(_sourceSink, &QVideoSink::videoFrameChanged, this, &UVCFrameRecorder::_onSourceFrameChanged, Qt::UniqueConnection);
    qCInfo(UVCFrameRecorderLog) << "Started frame-based recording to" << filePath;
}

void UVCFrameRecorder::stop()
{
    if (_sourceSink) {
        (void) disconnect(_sourceSink, &QVideoSink::videoFrameChanged, this, &UVCFrameRecorder::_onSourceFrameChanged);
        _sourceSink = nullptr;
    }

    // Frame processing is asynchronous now (see _onSourceFrameChanged), so a frame may still be
    // in flight on the worker thread. Let it finish before stopping the recorder, otherwise it
    // would submit into an already-stopped encoder. A blocking no-op call is the simplest way
    // to wait for the worker's queue to drain - anything already queued runs first.
    if (_worker) {
        (void) QMetaObject::invokeMethod(_worker, [](){}, Qt::BlockingQueuedConnection);
    }

#ifdef Q_OS_ANDROID
    if (_hwEncoder.isStarted()) {
        _hwEncoder.stop();
        emit recordingActiveChanged(false);
        qCInfo(UVCFrameRecorderLog) << "Stopped frame-based recording";
    }
#else
    if (_recorder.recorderState() != QMediaRecorder::StoppedState) {
        _recorder.stop();
        qCInfo(UVCFrameRecorderLog) << "Stopped frame-based recording";
    }
#endif
}

void UVCFrameRecorder::_onSourceFrameChanged()
{
    if (!_sourceSink) {
        return;
    }
    const QVideoFrame frame = _sourceSink->videoFrame();
    if (!frame.isValid()) {
        return;
    }
    // AX12 PERFORMANCE: everything below (GPU->CPU copy, rotation, JPEG encode submission) used
    // to run inline on the UI thread. At 720p it was survivable; at 1080p (2.25x the pixels) it
    // starved the UI thread outright - the preview froze for ~5s at a time and the recording
    // timer crawled. Now the UI thread does the absolute minimum (grab the frame, drop it if
    // the worker is still busy) and hands the real work to _workerThread.
    //
    // Dropping when busy is deliberate: for a live recording, skipping a frame is strictly
    // better than queueing unboundedly (which would balloon memory and add latency without
    // ever catching up).
    // AX12: pace frames to the target rate. The preview sink delivers frames faster than 30/s
    // (wall-clock recordings measured ~42fps average), so simply stamping every arriving frame
    // at a constant 1/30s interval would stretch the timeline into slow motion. Skip frames that
    // arrive before their slot is due, so the recording stays in sync with real time AND has a
    // constant declared rate.
    const qint64 elapsedUs = _elapsedTimer.nsecsElapsed() / 1000;
    const qint64 nextFrameDueUs = (_frameIndex * 1000000LL) / kRecordingFrameRate;
    if (elapsedUs < nextFrameDueUs) {
        return;
    }

    if (_frameInFlight.loadAcquire()) {
        return;
    }
    _frameInFlight.storeRelease(1);

    // AX12: timestamps are generated as a CONSTANT frame rate (frame N at N * 1/30s), not from
    // the wall clock at which each frame happened to arrive.
    //
    // Wall-clock timestamps produced a variable-frame-rate file: the reported rate drifted to
    // ~42fps with a 10-73fps spread, the track duration in the header disagreed with the media
    // data (MediaInfo showed an mdhd_Duration mismatch), and Android's built-in player refused
    // to open the result - even though desktop players and the same device's other apps were
    // fine with it. A recording written at a steady declared rate matches what the encoder was
    // configured for (KEY_FRAME_RATE=30) and plays everywhere.
    const qint64 timestampUs = (_frameIndex++ * 1000000LL) / kRecordingFrameRate;
    (void) QMetaObject::invokeMethod(_worker, [this, frame, timestampUs]() {
        _processFrame(frame, timestampUs);
    }, Qt::QueuedConnection);
}

void UVCFrameRecorder::_processFrame(const QVideoFrame &frame, qint64 timestampUs)
{
    // Runs on _workerThread - see _onSourceFrameChanged().

#ifdef Q_OS_ANDROID
    // Hardware path. Nothing expensive happens here: no GPU->CPU QImage round-trip, no
    // per-pixel rotation, no CPU compression. The camera already delivers YUV420P, which is
    // exactly what MediaCodec wants, and rotation is a container flag applied at playback.
    if (!_hwEncoder.isStarted()) {
        _frameWidth = frame.width();
        _frameHeight = frame.height();
        if ((_frameWidth <= 0) || (_frameHeight <= 0)) {
            _frameInFlight.storeRelease(0);
            return;
        }
        // ~0.1 bits per pixel per frame at 30fps is a reasonable quality/size tradeoff for
        // H.264 (roughly 8 Mbps at 1080p30, 3.5 Mbps at 720p30).
        const int bitRate = static_cast<int>(_frameWidth * _frameHeight * 30 * 0.1);

        // _rotationDegrees comes straight from the dedicated uvcRecordingRotation setting and
        // is already in MediaMuxer's clockwise convention - no conversion. (Earlier attempts
        // derived it from the preview's rotation instead, with a conversion that was wrong in
        // one direction and then wrong in the other; the two rotations simply aren't related.)
        if (!_hwEncoder.start(_frameWidth, _frameHeight, bitRate, _rotationDegrees, _pendingFilePath)) {
            emit errorOccurred(QStringLiteral("Failed to start the hardware video encoder (MediaCodec)."));
            emit recordingActiveChanged(false);
            _frameInFlight.storeRelease(0);
            return;
        }
    }

    _hwEncoder.encodeFrame(frame, timestampUs);
    _frameInFlight.storeRelease(0);
    return;
#else
    // Desktop fallback: Qt Multimedia, with the CPU-side conversion and rotation this path
    // requires. Android never gets here.
    QImage image = frame.toImage();
    if (image.isNull()) {
        _frameInFlight.storeRelease(0);
        return;
    }

    if (_rotationDegrees != 0) {
        image = image.transformed(QTransform().rotate(_rotationDegrees), Qt::FastTransformation);
    }

    QVideoFrame cpuFrame(image);
    if (!cpuFrame.isValid()) {
        _frameInFlight.storeRelease(0);
        return;
    }

    cpuFrame.setStartTime(timestampUs);
    cpuFrame.setEndTime(timestampUs);

    (void) _frameInput.sendVideoFrame(cpuFrame);
    _frameInFlight.storeRelease(0);
#endif
}
