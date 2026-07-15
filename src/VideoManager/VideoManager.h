/****************************************************************************
 *
 * (c) 2009-2024 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#pragma once

#include <QtCore/QLoggingCategory>
#include <QtCore/QObject>
#include <QtCore/QRunnable>
#include <QtCore/QSize>
// #include <QtQmlIntegration/QtQmlIntegration>

Q_DECLARE_LOGGING_CATEGORY(VideoManagerLog)

class QQuickWindow;
class FinishVideoInitialization;
class SubtitleWriter;
class UVCFrameRecorder;
class Vehicle;
class VideoReceiver;
class VideoSettings;

class VideoManager : public QObject
{
    Q_OBJECT
    // QML_ELEMENT
    // QML_UNCREATABLE("")
    Q_MOC_INCLUDE("Vehicle.h")
    Q_PROPERTY(bool     gstreamerEnabled        READ gstreamerEnabled                           CONSTANT)
    Q_PROPERTY(bool     qtmultimediaEnabled     READ qtmultimediaEnabled                        CONSTANT)
    Q_PROPERTY(bool     uvcEnabled              READ uvcEnabled                                 CONSTANT)
    Q_PROPERTY(bool     autoStreamConfigured    READ autoStreamConfigured                       NOTIFY autoStreamConfiguredChanged)
    Q_PROPERTY(bool     decoding                READ decoding                                   NOTIFY decodingChanged)
    Q_PROPERTY(bool     fullScreen              READ fullScreen             WRITE setfullScreen NOTIFY fullScreenChanged)
    Q_PROPERTY(bool     hasThermal              READ hasThermal                                 NOTIFY decodingChanged)
    Q_PROPERTY(bool     hasVideo                READ hasVideo                                   NOTIFY hasVideoChanged)
    Q_PROPERTY(bool     isStreamSource          READ isStreamSource                             NOTIFY isStreamSourceChanged)
    Q_PROPERTY(bool     isUvc                   READ isUvc                                      NOTIFY isUvcChanged)
    Q_PROPERTY(bool     recording               READ recording                                  NOTIFY recordingChanged)
    Q_PROPERTY(bool     streaming               READ streaming                                  NOTIFY streamingChanged)
    Q_PROPERTY(double   aspectRatio             READ aspectRatio                                NOTIFY aspectRatioChanged)
    Q_PROPERTY(double   hfov                    READ hfov                                       NOTIFY aspectRatioChanged)
    Q_PROPERTY(double   thermalAspectRatio      READ thermalAspectRatio                         NOTIFY aspectRatioChanged)
    Q_PROPERTY(double   thermalHfov             READ thermalHfov                                NOTIFY aspectRatioChanged)
    Q_PROPERTY(QSize    videoSize               READ videoSize                                  NOTIFY videoSizeChanged)
    Q_PROPERTY(QString  imageFile               READ imageFile                                  NOTIFY imageFileChanged)
    Q_PROPERTY(QString  uvcVideoSourceID        READ uvcVideoSourceID                           NOTIFY uvcVideoSourceIDChanged)

public:
    explicit VideoManager(QObject *parent = nullptr);
    ~VideoManager();

    static VideoManager *instance();
    static void registerQmlTypes();

    Q_INVOKABLE void grabImage(const QString &imageFile = QString());
    Q_INVOKABLE void startRecording(const QString &videoFile = QString());
    Q_INVOKABLE void startVideo();
    Q_INVOKABLE void stopRecording();
    Q_INVOKABLE void stopVideo();

    void init(QQuickWindow *rootWindow);
    void cleanup();
    bool autoStreamConfigured() const;
    bool decoding() const { return _decoding; }
    bool fullScreen() const { return _fullScreen; }
    bool hasThermal() const;
    bool hasVideo() const;
    bool isStreamSource() const;
    bool isUvc() const;
    bool recording() const { return _recording; }
    bool streaming() const { return _streaming; }
    double aspectRatio() const;
    double hfov() const;
    double thermalAspectRatio() const;
    double thermalHfov() const;
    QSize videoSize() const { return _videoSize; }
    QString imageFile() const { return _imageFile; }
    QString uvcVideoSourceID() const { return _uvcVideoSourceID; }
    void setfullScreen(bool on);
    static bool gstreamerEnabled();
    static bool qtmultimediaEnabled();
    static bool uvcEnabled();

signals:
    void aspectRatioChanged();
    void autoStreamConfiguredChanged();
    void decodingChanged();
    void fullScreenChanged();
    void hasVideoChanged();
    void imageFileChanged(const QString &filename);
    void isAutoStreamChanged();
    void isStreamSourceChanged();
    void isUvcChanged();
    void recordingChanged();
    void recordingStarted(const QString &filename);
    void streamingChanged();
    void uvcVideoSourceIDChanged();
    void videoSizeChanged();

    // AX12: UVC video (e.g. the Rear Camera/HDMI-in source) is captured and rendered entirely
    // through a QML CaptureSession/Camera (see FlightDisplayViewUVC.qml) - it never goes
    // through the VideoReceiver-based pipeline the rest of startRecording()/stopRecording()
    // below relies on, so recording for a UVC source needs a separate bridge: QML listens for
    // these signals and drives its own MediaRecorder, then reports state back via
    // notifyUvcRecordingStateChanged().
    void requestUvcStartRecording(const QString &filePath);
    void requestUvcStopRecording();

public:
    /// Rebuilds the video source list from the currently live device list, and (re)tries
    /// auto-selecting/healing the rear camera if applicable. Callable from QML so the Video
    /// Settings page can force a fresh, in-sync list every time it's opened, rather than
    /// relying solely on the background retries during the first few seconds after startup.
    Q_INVOKABLE void refreshVideoSources();

    /// AX12 DIAGNOSTIC: shows an in-app popup with the exact reason startRecording() may be
    /// silently doing nothing (no active/started video receiver, no save path, etc). Called
    /// automatically by FlyViewVideoRecordButton if recording doesn't actually start shortly
    /// after being requested.
    Q_INVOKABLE void showRecordingDiagnostics() const;

    /// AX12: called by FlightDisplayViewUVC.qml's MediaRecorder whenever its actual recording
    /// state changes, so the existing recording/recordingChanged property (which the rest of
    /// the UI, e.g. FlyViewVideoRecordButton, already listens to) reflects reality for UVC
    /// sources too.
    Q_INVOKABLE void notifyUvcRecordingStateChanged(bool active);

    /// AX12: shows the raw MediaRecorder error as an in-app popup - console.warn() isn't
    /// reliably visible on this device/build, and a recorder failure otherwise just silently
    /// reverts the record button with no explanation.
    Q_INVOKABLE void showUvcRecordingError(const QString &errorString) const;

    /// AX12: frame-based UVC recording - pulls frames from the given preview QVideoSink
    /// (passed from QML as VideoOutput.videoSink) and encodes them via a separate
    /// QVideoFrameInput capture session. See UVCFrameRecorder for why the direct
    /// camera-attached MediaRecorder approach doesn't work on this device.
    Q_INVOKABLE void startUvcFrameRecording(QObject *videoSink, const QString &filePath);
    Q_INVOKABLE void stopUvcFrameRecording();

private slots:
    void _communicationLostChanged(bool communicationLost);
    void _setActiveVehicle(Vehicle *vehicle);
    void _videoSourceChanged();

private:
    void _initVideoReceiver(VideoReceiver *receiver, QQuickWindow *window);
    bool _updateAutoStream(VideoReceiver *receiver);
    bool _updateUVC(VideoReceiver *receiver);
    bool _updateSettings(VideoReceiver *receiver);
    bool _updateVideoUri(VideoReceiver *receiver, const QString &uri);
    void _restartAllVideos();
    void _restartVideo(VideoReceiver *receiver);
    void _startReceiver(VideoReceiver *receiver);
    void _stopReceiver(VideoReceiver *receiver);
    static void _cleanupOldVideos();

    /// AX12: returns VideoSettings::videoSavePath() if the user has set an override there,
    /// otherwise falls back to AppSettings::videoSavePath() (the general app save path +
    /// /Video), exactly the previous, only behavior. Static since _cleanupOldVideos() (the
    /// other consumer of a save path) is also static.
    static QString _effectiveVideoSavePath();

    // AX12: Camera permission is normally only requested lazily, once a UVCReceiver is
    // actually constructed (i.e. after a UVC source has already been selected). That's too
    // late to pick a sensible default: QMediaDevices::videoInputs() returns an empty list
    // without permission, so any one-time "default value" computed at VideoSettings
    // construction time will almost always miss the HDMI-in "rear camera" device. Instead,
    // proactively request permission and actively (re-)try selecting the device once it's
    // actually enumerable, instead of relying on a single early snapshot.
    void _refreshVideoSourcesAndAutoSelect();
    void _healCorruptedVideoSourceIfNeeded();
    void _tryAutoSelectRearCamera();

    QList<VideoReceiver*> _videoReceivers;

    SubtitleWriter *_subtitleWriter = nullptr;
    VideoSettings *_videoSettings = nullptr;

    bool _initialized = false;
    bool _fullScreen = false;
    QAtomicInteger<bool> _decoding = false;
    QAtomicInteger<bool> _recording = false;
    UVCFrameRecorder *_uvcFrameRecorder = nullptr; ///< AX12: lazily created on first use
    QAtomicInteger<bool> _streaming = false;
    QSize _videoSize;
    QString _imageFile;
    QString _uvcVideoSourceID;
    Vehicle *_activeVehicle = nullptr;

    bool _autoSelectRearCameraDone = false;
    int  _autoSelectRearCameraRetriesLeft = 10;
};

/*===========================================================================*/

class FinishVideoInitialization : public QRunnable
{
public:
    FinishVideoInitialization();
    ~FinishVideoInitialization();

    void run() final;
};
