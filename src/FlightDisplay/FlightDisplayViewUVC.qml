/****************************************************************************
 *
 * (c) 2009-2020 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

import QtQuick
import QtMultimedia

import QGroundControl

Rectangle {
    id:                 _root
    width:              parent.width
    height:             parent.height
    color:              Qt.rgba(0,0,0,0.75)
    clip:               true
    anchors.centerIn:   parent
    visible:            _videoManager.isUvc

    property var _videoManager:    QGroundControl.videoManager
    property var _videoSettings:   QGroundControl.settingsManager.videoSettings

    MediaDevices {
        id: mediaDevices

        function findCameraDevice(cameraId) {
            var videoInputs = mediaDevices.videoInputs
            for (var i = 0; i < videoInputs.length; i++) {
                if (videoInputs[i].description === cameraId) {
                    return videoInputs[i]
                }
            }
            return mediaDevices.defaultVideoInput
        }
    }

    CaptureSession {
        camera: Camera {
            id:             camera
            cameraDevice:   mediaDevices.findCameraDevice(_videoManager.uvcVideoSourceID)
            active:         _videoManager.isUvc

            // AX12: the actual root cause of "Could not initialize encoder" - camera.cameraFormat
            // was left completely unset (QSize(-1,-1), all-zero frame rates), confirmed via the
            // recording-error diagnostic dump. Preview happily displays whatever comes through
            // regardless, but the encoder needs a concrete, valid format to configure itself.
            // Picks the user's manually-chosen resolution (Settings -> Video) if set and still
            // available on this device; otherwise the highest-resolution format the device
            // actually reports supporting (see camera.cameraDevice.videoFormats), preferring
            // standard 1080p if present.
            function pickCameraFormat() {
                var formats = cameraDevice.videoFormats
                if (formats.length === 0) {
                    return null
                }

                var manual = QGroundControl.settingsManager.videoSettings.uvcRecordingResolution.rawValue
                if (manual !== "") {
                    var parts = manual.split("x")
                    var manualW = parseInt(parts[0])
                    var manualH = parseInt(parts[1])
                    for (var m = 0; m < formats.length; m++) {
                        if (formats[m].resolution.width === manualW && formats[m].resolution.height === manualH) {
                            return formats[m]
                        }
                    }
                    // Saved choice isn't available on this device (e.g. camera changed) - fall
                    // through to auto-selection below rather than failing outright.
                }

                for (var i = 0; i < formats.length; i++) {
                    if (formats[i].resolution.width === 1920 && formats[i].resolution.height === 1080) {
                        return formats[i]
                    }
                }
                var best = formats[0]
                for (var j = 1; j < formats.length; j++) {
                    if ((formats[j].resolution.width * formats[j].resolution.height) >
                            (best.resolution.width * best.resolution.height)) {
                        best = formats[j]
                    }
                }
                return best
            }

            function applyCameraFormat() {
                var fmt = pickCameraFormat()
                if (fmt) {
                    cameraFormat = fmt
                }
            }

            // AX12: the initial binding of cameraDevice at construction does NOT emit
            // cameraDeviceChanged (QML only emits change signals for later changes, not the
            // initial value), so onCameraDeviceChanged alone never ran in the common case
            // where the camera is already present at startup - leaving cameraFormat unset
            // (QSize(-1,-1)) and recording broken. Apply at every relevant lifecycle point.
            Component.onCompleted: applyCameraFormat()

            onCameraDeviceChanged: applyCameraFormat()

            onActiveChanged: {
                if (active) {
                    applyCameraFormat()
                }
            }
        }
        videoOutput: videoOutput
    }

    // AX12: UVC video is captured/rendered entirely through this QML CaptureSession, so
    // recording has to be driven from here too - the C++ VideoManager::startRecording()/
    // stopRecording() (built for the GStreamer-based streaming receivers) has no visibility
    // into this pipeline at all. Recording itself is done by VideoManager's frame-based
    // recorder (UVCFrameRecorder), which pulls the already-decoded frames out of this view's
    // videoOutput.videoSink and encodes them in a completely separate capture session -
    // attaching a MediaRecorder directly to the Camera above consistently failed with "Could
    // not initialize encoder" on this device even with a fully valid explicit cameraFormat
    // (the HDMI-in camera HAL evidently doesn't support the direct recording use-case).

    Connections {
        target: _videoManager

        function onRequestUvcStartRecording(filePath) {
            _videoManager.startUvcFrameRecording(videoOutput.videoSink, filePath)
        }

        function onRequestUvcStopRecording() {
            _videoManager.stopUvcFrameRecording()
        }
    }

    VideoOutput {
        id:             videoOutput
        anchors.fill:   parent
        fillMode:       VideoOutput.PreserveAspectCrop
        // The AX12 (and similar Android devices) expose an HDMI-in FPV VRX to Qt Multimedia
        // as a plain "camera" via the Android Camera2 HAL. That HAL reports a fixed
        // sensor-orientation meant for a physical rear-facing phone camera, which does not
        // apply to a pass-through HDMI source, so the frame arrives pre-rotated. Compensate
        // for it here rather than baking in a single hard-coded value, since the correct
        // rotation can depend on the specific VRX/HDMI-in implementation.
        orientation:    _videoSettings.uvcVideoRotation.rawValue
    }
}
