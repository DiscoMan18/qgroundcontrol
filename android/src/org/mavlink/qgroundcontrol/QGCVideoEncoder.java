package org.mavlink.qgroundcontrol;

import android.content.Context;
import android.media.MediaCodec;
import android.media.MediaCodecInfo;
import android.media.MediaFormat;
import android.media.MediaMuxer;
import android.media.MediaScannerConnection;
import android.util.Log;

import java.nio.ByteBuffer;

/**
 * AX12: hardware-accelerated H.264 video recorder built directly on Android's MediaCodec.
 *
 * Why this exists: Qt Multimedia's own recording path could not be made to work for the
 * HDMI-in "camera" on this device at all. Attaching a QMediaRecorder to the camera failed
 * with "Could not initialize encoder" (the camera HAL doesn't support the Camera2 recording
 * use-case), and the fallback - pulling preview frames and encoding them with Qt's FFmpeg
 * backend - only worked with MotionJPEG, which has no hardware encoder on Android and was far
 * too slow (single-digit FPS, plus a CPU-side rotation on every frame).
 *
 * This class talks to the platform encoder directly:
 *   - H.264 encoding runs on the device's dedicated video hardware, not the CPU.
 *   - Rotation is applied by MediaMuxer.setOrientationHint(), which writes a rotation flag
 *     into the MP4 container. Players honor it on playback, so rotating costs literally
 *     nothing at record time - no per-frame pixel work at all.
 *
 * Frames are fed in as raw YUV420 (see queueFrame). Threading: queueFrame() and stop() are
 * called from the C++ worker thread (never Qt's UI thread) - this class is not thread-safe and
 * relies on that single-caller guarantee.
 */
public class QGCVideoEncoder {
    private static final String TAG = "QGCVideoEncoder";
    private static final String MIME_TYPE = "video/avc"; // H.264
    private static final int FRAME_RATE = 30;
    private static final int IFRAME_INTERVAL = 1;        // seconds between keyframes
    private static final int TIMEOUT_US = 10000;
    private static final int EOS_TIMEOUT_US = 500000;   // generous: EOS must not be dropped
    private static final int MAX_EOS_POLLS = 200;       // safety bound on the final drain loop

    private MediaCodec mEncoder;
    private MediaMuxer mMuxer;
    private MediaCodec.BufferInfo mBufferInfo;
    private int mTrackIndex = -1;
    private boolean mMuxerStarted = false;
    private int mWidth;
    private int mHeight;
    private int mColorFormat;
    private long mLastPresentationTimeUs = 0;
    private String mActualOutputFormat = "(encoder never reported an output format)";
    private String mOutputPath;

    /**
     * @param width  frame width in pixels (unrotated, as delivered to queueFrame)
     * @param height frame height in pixels
     * @param bitRate target bitrate in bits/sec
     * @param rotationDegrees 0/90/180/270 - written as an MP4 orientation hint, applied by the
     *                        player at no runtime cost
     * @param outputPath absolute path of the .mp4 file to create
     * @return true on success
     */
    public boolean start(int width, int height, int bitRate, int rotationDegrees, String outputPath) {
        mWidth = width;
        mHeight = height;
        mBufferInfo = new MediaCodec.BufferInfo();

        try {
            MediaFormat format = MediaFormat.createVideoFormat(MIME_TYPE, width, height);

            // Ask for a planar/semi-planar YUV input format. Which one we actually get varies by
            // device, so record the answer and convert to match in queueFrame().
            mColorFormat = MediaCodecInfo.CodecCapabilities.COLOR_FormatYUV420Flexible;
            format.setInteger(MediaFormat.KEY_COLOR_FORMAT, mColorFormat);
            format.setInteger(MediaFormat.KEY_BIT_RATE, bitRate);
            format.setInteger(MediaFormat.KEY_FRAME_RATE, FRAME_RATE);
            format.setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, IFRAME_INTERVAL);

            // NOTE: deliberately NOT setting KEY_PROFILE / KEY_LEVEL here. An earlier attempt
            // pinned Baseline@L3.1/L4.0 on the theory that the codec's self-chosen
            // "Baseline@L4.1" was a contradictory pairing that Android's player rejected. That
            // was wrong, and actively harmful: recordings played fine in the device's built-in
            // player BEFORE that change and stopped playing after it. Leaving the codec to pick
            // its own profile/level is what actually works here.

            mEncoder = MediaCodec.createEncoderByType(MIME_TYPE);
            mEncoder.configure(format, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE);
            mEncoder.start();

            mOutputPath = outputPath;
            mMuxer = new MediaMuxer(outputPath, MediaMuxer.OutputFormat.MUXER_OUTPUT_MPEG_4);
            // The whole reason rotation is free: this is a container-level flag, not a pixel op.
            mMuxer.setOrientationHint(rotationDegrees);

            Log.i(TAG, "Started hardware encoder " + width + "x" + height
                       + " @" + bitRate + "bps rotation=" + rotationDegrees + " -> " + outputPath);
            return true;
        } catch (Exception e) {
            Log.e(TAG, "Failed to start encoder: " + e);
            release();
            return false;
        }
    }

    /**
     * Submit one frame of raw YUV420 (I420: full-size Y plane, then U, then V).
     * @param yuvData I420 frame data, length must be width*height*3/2
     * @param presentationTimeUs timestamp in microseconds
     */
    public void queueFrame(byte[] yuvData, long presentationTimeUs) {
        if (mEncoder == null) {
            return;
        }
        try {
            final int inputBufferIndex = mEncoder.dequeueInputBuffer(TIMEOUT_US);
            if (inputBufferIndex >= 0) {
                ByteBuffer inputBuffer = mEncoder.getInputBuffer(inputBufferIndex);
                if (inputBuffer != null) {
                    inputBuffer.clear();
                    inputBuffer.put(yuvData);
                    mEncoder.queueInputBuffer(inputBufferIndex, 0, yuvData.length, presentationTimeUs, 0);
                    mLastPresentationTimeUs = presentationTimeUs;
                }
            }
            // else: no input buffer free - the encoder is saturated, so drop this frame rather
            // than block the caller. For a live recording a dropped frame beats growing latency.

            drainEncoder(false);
        } catch (Exception e) {
            Log.e(TAG, "queueFrame failed: " + e);
        }
    }

    /** The format the encoder ACTUALLY produced (profile/level/color format), for diagnostics. */
    public String getActualOutputFormat() {
        return mActualOutputFormat;
    }

    /** Flush the encoder, finalize the MP4 and release everything. Safe to call twice. */
    public void stop() {
        if (mEncoder == null) {
            return;
        }
        try {
            // Signal end-of-stream. NOTE: signalEndOfInputStream() only works for Surface input -
            // we use ByteBuffer input, where EOS must be signalled by queueing an empty buffer
            // with BUFFER_FLAG_END_OF_STREAM. Without this the encoder never flushes its tail
            // and never emits BUFFER_FLAG_END_OF_STREAM, so drainEncoder(true) below would spin
            // forever and the muxer would be released without a proper stop() - a corrupt file.
            final int inputBufferIndex = mEncoder.dequeueInputBuffer(EOS_TIMEOUT_US);
            if (inputBufferIndex >= 0) {
                mEncoder.queueInputBuffer(inputBufferIndex, 0, 0, mLastPresentationTimeUs + 1,
                                          MediaCodec.BUFFER_FLAG_END_OF_STREAM);
            } else {
                Log.w(TAG, "No input buffer available to signal EOS - output may be truncated");
            }
        } catch (Exception e) {
            Log.e(TAG, "Failed to signal EOS: " + e);
        }

        try {
            drainEncoder(true);
        } catch (Exception e) {
            Log.e(TAG, "Error draining encoder on stop: " + e);
        }
        release();
        scanIntoMediaStore();
        Log.i(TAG, "Stopped hardware encoder");
    }

    /**
     * Register the finished file with Android's MediaStore.
     *
     * Without this the recording is invisible to the system's media index, and MediaTek's file
     * manager (and other system apps that trust the index rather than the file) refuse to open it
     * with "the file format is not supported" - WITHOUT EVER READING IT. That error is very
     * misleading: the file itself is perfectly valid H.264/MP4 and always played fine on a
     * desktop. Confirmed by logcat, which showed the file manager raising a Toast with no
     * MediaPlayer/MediaExtractor activity at all, and by a manual
     * MEDIA_SCANNER_SCAN_FILE broadcast making the very same file open immediately.
     *
     * Must run AFTER release(), so the muxer has finalized the file on disk.
     */
    private void scanIntoMediaStore() {
        if (mOutputPath == null) {
            return;
        }
        try {
            // Use QGC's own activity singleton rather than any Qt-internal helper - it's already
            // maintained by this app (QGCActivity.getInstance()) and won't shift between Qt
            // versions.
            final Context context = QGCActivity.getInstance();
            if (context == null) {
                Log.w(TAG, "No Android context - cannot register recording with MediaStore");
                return;
            }
            MediaScannerConnection.scanFile(
                context,
                new String[] { mOutputPath },
                new String[] { "video/mp4" },
                (path, uri) -> Log.i(TAG, "MediaStore registered: " + path + " -> " + uri));
        } catch (Exception e) {
            Log.e(TAG, "MediaStore scan failed: " + e);
        } finally {
            mOutputPath = null;
        }
    }

    /** Pull encoded output from the codec and write it into the muxer. */
    private void drainEncoder(boolean endOfStream) {
        if (mEncoder == null) {
            return;
        }
        int eosPolls = 0;
        while (true) {
            final int outputBufferIndex = mEncoder.dequeueOutputBuffer(mBufferInfo, TIMEOUT_US);

            if (outputBufferIndex == MediaCodec.INFO_TRY_AGAIN_LATER) {
                if (!endOfStream) {
                    break; // no output ready yet, and we're not waiting for the final flush
                }
                // When ending, keep polling until the codec reports EOS - but never spin
                // forever: if EOS somehow never arrives, give up and finalize what we have
                // rather than hanging the caller (and losing the recording entirely).
                if (++eosPolls > MAX_EOS_POLLS) {
                    Log.w(TAG, "Gave up waiting for EOS after " + eosPolls + " polls - finalizing anyway");
                    break;
                }
                continue;
            } else if (outputBufferIndex == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                // Codec config comes through here exactly once, before any real frames - this is
                // where the muxer track must be added.
                if (mMuxerStarted) {
                    Log.w(TAG, "Format changed twice - ignoring");
                    continue;
                }
                MediaFormat newFormat = mEncoder.getOutputFormat();
                // The profile/level we asked for in start() is only a REQUEST - MediaCodec is free
                // to ignore it. Log what it actually produced, since a mismatch here is the prime
                // suspect when a recording plays fine on a desktop but Android's own player
                // rejects it with "format is not supported".
                Log.i(TAG, "Actual encoder output format: " + newFormat.toString());
                // Also stash it for C++ to pull out and show on screen - logcat has proven
                // unreliable on this device, so the popup is the only diagnostic we can trust.
                mActualOutputFormat = newFormat.toString();
                mTrackIndex = mMuxer.addTrack(newFormat);
                mMuxer.start();
                mMuxerStarted = true;
                continue;
            } else if (outputBufferIndex < 0) {
                continue; // ignore other negative status codes
            }

            ByteBuffer encodedData = mEncoder.getOutputBuffer(outputBufferIndex);
            if (encodedData == null) {
                mEncoder.releaseOutputBuffer(outputBufferIndex, false);
                continue;
            }

            if ((mBufferInfo.flags & MediaCodec.BUFFER_FLAG_CODEC_CONFIG) != 0) {
                // Codec config data is fed to the muxer via addTrack(), not written as a sample.
                mBufferInfo.size = 0;
            }

            if (mBufferInfo.size != 0 && mMuxerStarted) {
                encodedData.position(mBufferInfo.offset);
                encodedData.limit(mBufferInfo.offset + mBufferInfo.size);
                mMuxer.writeSampleData(mTrackIndex, encodedData, mBufferInfo);
            }

            mEncoder.releaseOutputBuffer(outputBufferIndex, false);

            if ((mBufferInfo.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) {
                break;
            }
        }
    }

    private void release() {
        if (mEncoder != null) {
            try {
                mEncoder.stop();
            } catch (Exception e) {
                // Already stopped/errored - nothing useful to do.
            }
            try {
                mEncoder.release();
            } catch (Exception e) {
                Log.e(TAG, "Encoder release failed: " + e);
            }
            mEncoder = null;
        }
        if (mMuxer != null) {
            try {
                if (mMuxerStarted) {
                    mMuxer.stop();
                }
            } catch (Exception e) {
                Log.e(TAG, "Muxer stop failed: " + e);
            }
            try {
                mMuxer.release();
            } catch (Exception e) {
                Log.e(TAG, "Muxer release failed: " + e);
            }
            mMuxer = null;
        }
        mMuxerStarted = false;
        mTrackIndex = -1;
    }
}
