/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

#include "AndroidVideoEncoder.h"
#include "QGCLoggingCategory.h"

#include <QtCore/QByteArray>
#include <QtCore/QJniEnvironment>
#include <QtMultimedia/QVideoFrame>
#include <QtMultimedia/QVideoFrameFormat>

QGC_LOGGING_CATEGORY(AndroidVideoEncoderLog, "qgc.android.videoencoder")

static const char *kEncoderClass = "org/mavlink/qgroundcontrol/QGCVideoEncoder";

AndroidVideoEncoder::~AndroidVideoEncoder()
{
    stop();
}

bool AndroidVideoEncoder::start(int width, int height, int bitRate, int rotationDegrees, const QString &filePath)
{
    if (_started) {
        return true;
    }

    _encoder = QJniObject(kEncoderClass);
    if (!_encoder.isValid()) {
        qCWarning(AndroidVideoEncoderLog) << "Failed to instantiate" << kEncoderClass;
        return false;
    }

    const QJniObject jPath = QJniObject::fromString(filePath);
    const jboolean ok = _encoder.callMethod<jboolean>(
        "start",
        "(IIIILjava/lang/String;)Z",
        static_cast<jint>(width),
        static_cast<jint>(height),
        static_cast<jint>(bitRate),
        static_cast<jint>(rotationDegrees),
        jPath.object<jstring>());

    if (!ok) {
        qCWarning(AndroidVideoEncoderLog) << "Java encoder start() returned false";
        _encoder = QJniObject();
        return false;
    }

    _started = true;
    qCInfo(AndroidVideoEncoderLog) << "Hardware encoder started" << width << "x" << height
                                    << "bitrate" << bitRate << "rotation" << rotationDegrees;
    return true;
}

void AndroidVideoEncoder::encodeFrame(const QVideoFrame &frame, qint64 presentationTimeUs)
{
    if (!_started || !_encoder.isValid()) {
        return;
    }

    QVideoFrame mappable = frame;
    if (!mappable.map(QVideoFrame::ReadOnly)) {
        qCWarning(AndroidVideoEncoderLog) << "Failed to map video frame";
        return;
    }

    // This device's HDMI-in camera delivers YUV420P (I420) natively, which is exactly what
    // MediaCodec's COLOR_FormatYUV420Flexible wants - so the planes copy straight across with
    // no color conversion at all. Bail out loudly rather than silently producing garbage if a
    // different source ever shows up here.
    if (mappable.pixelFormat() != QVideoFrameFormat::Format_YUV420P) {
        qCWarning(AndroidVideoEncoderLog) << "Unsupported pixel format for hardware encode:"
                                           << mappable.pixelFormat() << "- expected Format_YUV420P";
        mappable.unmap();
        return;
    }

    const int width = mappable.width();
    const int height = mappable.height();
    const int chromaWidth = width / 2;
    const int chromaHeight = height / 2;

    QByteArray i420;
    i420.resize((width * height) + (2 * chromaWidth * chromaHeight));
    char *dst = i420.data();

    // Copy row by row: the source has a bytesPerLine (stride) that may exceed the visible width
    // (hardware likes padded rows), so a straight memcpy of the whole plane would embed that
    // padding into the encoder's input and skew the image.
    for (int plane = 0; plane < 3; ++plane) {
        const int planeWidth = (plane == 0) ? width : chromaWidth;
        const int planeHeight = (plane == 0) ? height : chromaHeight;
        const int stride = mappable.bytesPerLine(plane);
        const uchar *src = mappable.bits(plane);
        if (!src) {
            qCWarning(AndroidVideoEncoderLog) << "Null plane" << plane;
            mappable.unmap();
            return;
        }
        for (int row = 0; row < planeHeight; ++row) {
            memcpy(dst, src + (static_cast<qsizetype>(row) * stride), planeWidth);
            dst += planeWidth;
        }
    }

    mappable.unmap();

    QJniEnvironment env;
    jbyteArray jFrame = env->NewByteArray(i420.size());
    if (!jFrame) {
        qCWarning(AndroidVideoEncoderLog) << "Failed to allocate JNI byte array";
        return;
    }
    env->SetByteArrayRegion(jFrame, 0, i420.size(), reinterpret_cast<const jbyte *>(i420.constData()));

    _encoder.callMethod<void>("queueFrame", "([BJ)V", jFrame, static_cast<jlong>(presentationTimeUs));

    env->DeleteLocalRef(jFrame);
    (void) env.checkAndClearExceptions();
}

QString AndroidVideoEncoder::actualOutputFormat() const
{
    if (!_encoder.isValid()) {
        return QStringLiteral("(encoder not available)");
    }
    return _encoder.callMethod<jstring>("getActualOutputFormat").toString();
}

void AndroidVideoEncoder::stop()
{
    if (!_started) {
        return;
    }
    if (_encoder.isValid()) {
        _encoder.callMethod<void>("stop");
    }
    _encoder = QJniObject();
    _started = false;
    qCInfo(AndroidVideoEncoderLog) << "Hardware encoder stopped";
}
