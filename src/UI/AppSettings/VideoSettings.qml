/****************************************************************************
 *
 * (c) 2009-2020 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/


import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtMultimedia

import QGroundControl
import QGroundControl.FactSystem
import QGroundControl.FactControls
import QGroundControl.Controls
import QGroundControl.ScreenTools

SettingsPage {
    property var    _settingsManager:            QGroundControl.settingsManager
    property var    _videoManager:              QGroundControl.videoManager
    property var    _videoSettings:             _settingsManager.videoSettings
    property string _videoSource:               _videoSettings.videoSource.rawValue
    property bool   _isGST:                     _videoManager.gstreamerEnabled
    property bool   _isStreamSource:            _videoManager.isStreamSource
    property bool   _isUDP264:                  _isStreamSource && (_videoSource === _videoSettings.udp264VideoSource)
    property bool   _isUDP265:                  _isStreamSource && (_videoSource === _videoSettings.udp265VideoSource)
    property bool   _isRTSP:                    _isStreamSource && (_videoSource === _videoSettings.rtspVideoSource)
    property bool   _isTCP:                     _isStreamSource && (_videoSource === _videoSettings.tcpVideoSource)
    property bool   _isMPEGTS:                  _isStreamSource && (_videoSource === _videoSettings.mpegtsVideoSource)
    property bool   _videoAutoStreamConfig:     _videoManager.autoStreamConfigured
    property bool   _videoSourceDisabled:       _videoSource === _videoSettings.disabledVideoSource
    property real   _urlFieldWidth:             ScreenTools.defaultFontPixelWidth * 40
    property bool   _requiresUDPUrl:            _isUDP264 || _isUDP265 || _isMPEGTS

    // AX12: keep the source list/current-selection in sync with the live device list every
    // time this page is opened, not just during the first few seconds after app startup.
    Component.onCompleted: _videoManager.refreshVideoSources()

    SettingsGroupLayout {
        Layout.fillWidth:   true
        heading:            qsTr("Video Source")
        headingDescription: _videoAutoStreamConfig ? qsTr("Mavlink camera stream is automatically configured") : ""
        enabled:            !_videoAutoStreamConfig

        LabelledFactComboBox {
            Layout.fillWidth:   true
            label:              qsTr("Source")
            indexModel:         false
            fact:               _videoSettings.videoSource
            visible:            fact.visible
        }
    }

    SettingsGroupLayout {
        Layout.fillWidth:   true
        heading:            qsTr("Connection")
        visible:            !_videoSourceDisabled && !_videoAutoStreamConfig && (_isTCP || _isRTSP | _requiresUDPUrl)

        LabelledFactTextField {
            Layout.fillWidth:           true
            textFieldPreferredWidth:    _urlFieldWidth
            label:                      qsTr("RTSP URL")
            fact:                       _videoSettings.rtspUrl
            visible:                    _isRTSP && _videoSettings.rtspUrl.visible
        }

        LabelledFactTextField {
            Layout.fillWidth:           true
            label:                      qsTr("TCP URL")
            textFieldPreferredWidth:    _urlFieldWidth
            fact:                       _videoSettings.tcpUrl
            visible:                    _isTCP && _videoSettings.tcpUrl.visible
        }

        LabelledFactTextField {
            Layout.fillWidth:           true
            textFieldPreferredWidth:    _urlFieldWidth
            label:                      qsTr("UDP URL")
            fact:                       _videoSettings.udpUrl
            visible:                    _requiresUDPUrl && _videoSettings.udpUrl.visible
        }
    }

    SettingsGroupLayout {
        Layout.fillWidth:   true
        heading:            qsTr("Settings")
        visible:            !_videoSourceDisabled

        LabelledFactTextField {
            Layout.fillWidth:   true
            label:              qsTr("Aspect Ratio")
            fact:               _videoSettings.aspectRatio
            visible:            !_videoAutoStreamConfig && _isStreamSource && _videoSettings.aspectRatio.visible
        }

        FactCheckBoxSlider {
            Layout.fillWidth:   true
            text:               qsTr("Stop recording when disarmed")
            fact:               _videoSettings.disableWhenDisarmed
            visible:            !_videoAutoStreamConfig && _isStreamSource && fact.visible
        }

        FactCheckBoxSlider {
            Layout.fillWidth:   true
            text:               qsTr("Low Latency Mode")
            fact:               _videoSettings.lowLatencyMode
            visible:            !_videoAutoStreamConfig && _isStreamSource && fact.visible && _isGST
        }

        LabelledFactComboBox {
            Layout.fillWidth:   true
            label:              qsTr("Video decode priority")
            fact:               _videoSettings.forceVideoDecoder
            visible:            fact.visible
            indexModel:         false
        }

        LabelledFactComboBox {
            Layout.fillWidth:   true
            label:              qsTr("HDMI/USB Camera Rotation")
            fact:               _videoSettings.uvcVideoRotation
            visible:            _videoManager.isUvc && fact.visible
            indexModel:         false
        }

        LabelledFactComboBox {
            Layout.fillWidth:   true
            label:              qsTr("Recording Rotation")
            fact:               _videoSettings.uvcRecordingRotation
            visible:            _videoManager.isUvc && fact.visible
            indexModel:         false
        }

        RowLayout {
            Layout.fillWidth:   true
            visible:            _videoManager.isUvc
            spacing:            ScreenTools.defaultFontPixelWidth

            QGCLabel { text: qsTr("Recording Resolution") }

            QGCComboBox {
                id:                     recordingResolutionCombo
                Layout.fillWidth:       true
                model:                  ["Auto (highest available)"]

                // AX12: recording resolution options are entirely device-dependent (see the
                // camera diagnostics from the "Could not initialize encoder" investigation -
                // this device supports a specific fixed list, not an arbitrary range), so this
                // is built dynamically from the actual connected UVC device instead of a
                // static enum, restricted to at least 1280x720 per the user's request.
                function rebuild() {
                    var options = [qsTr("Auto (highest available)")]
                    var values = [""]

                    var devices = resolutionMediaDevices.videoInputs
                    var current = null
                    for (var d = 0; d < devices.length; d++) {
                        if (devices[d].description === _videoSettings.videoSource.rawValue) {
                            current = devices[d]
                            break
                        }
                    }
                    if (current) {
                        var formats = current.videoFormats
                        var seen = {}
                        for (var i = 0; i < formats.length; i++) {
                            var w = formats[i].resolution.width
                            var h = formats[i].resolution.height
                            if (w >= 1280 && h >= 720) {
                                var key = w + "x" + h
                                if (!seen[key]) {
                                    seen[key] = true
                                    options.push(key)
                                    values.push(key)
                                }
                            }
                        }
                    }

                    model = options
                    recordingResolutionCombo._values = values
                    var saved = _videoSettings.uvcRecordingResolution.rawValue
                    var idx = values.indexOf(saved)
                    currentIndex = (idx >= 0) ? idx : 0
                }

                property var _values: [""]

                onActivated: (index) => {
                    _videoSettings.uvcRecordingResolution.rawValue = _values[index]
                }

                MediaDevices { id: resolutionMediaDevices }

                Component.onCompleted:                     rebuild()
                Connections {
                    target:                                 resolutionMediaDevices
                    function onVideoInputsChanged()          { recordingResolutionCombo.rebuild() }
                }
                Connections {
                    target:                                 _videoSettings.videoSource
                    function onRawValueChanged()             { recordingResolutionCombo.rebuild() }
                }
            }
        }
    }

    SettingsGroupLayout {
        Layout.fillWidth: true
        heading:            qsTr("Local Video Storage")

        LabelledFactComboBox {
            Layout.fillWidth:   true
            label:              qsTr("Record File Format")
            fact:               _videoSettings.recordingFormat
            visible:            _videoSettings.recordingFormat.visible
        }

        FactCheckBoxSlider {
            Layout.fillWidth:   true
            text:               qsTr("Auto-Delete Saved Recordings")
            fact:               _videoSettings.enableStorageLimit
            visible:            fact.visible
        }

        LabelledFactTextField {
            Layout.fillWidth:   true
            label:              qsTr("Max Storage Usage")
            fact:               _videoSettings.maxVideoSize
            visible:            fact.visible
            enabled:            _videoSettings.enableStorageLimit.rawValue
        }

        RowLayout {
            Layout.fillWidth:   true
            spacing:            ScreenTools.defaultFontPixelWidth * 2

            ColumnLayout {
                Layout.fillWidth:   true
                spacing:            0

                QGCLabel { text: qsTr("Video Save Path") }
                QGCLabel {
                    Layout.fillWidth:   true
                    font.pointSize:     ScreenTools.smallFontPointSize
                    text:               _videoSettings.videoSavePath.rawValue === ""
                                            ? qsTr("<default location>")
                                            : _videoSettings.videoSavePath.value
                    elide:              Text.ElideMiddle
                }
            }

            QGCButton {
                text:       qsTr("Browse")
                onClicked:  videoSavePathBrowseDialog.openForLoad()

                // AX12: folder must be left empty here - on Android, QGCFileDialog only
                // falls through to the native (Storage Access Framework-backed) folder
                // picker when its "folder" property is empty; otherwise it opens the
                // wrong dialog (QGC's own in-app file browser, meant for browsing files
                // by extension within an already-known folder, not for picking a new one).
                QGCFileDialog {
                    id:                 videoSavePathBrowseDialog
                    title:              qsTr("Choose the folder to save recorded video in")
                    selectFolder:       true
                    onAcceptedForLoad:  (file) => {
                        var path = file
                        if (path.indexOf("content://") === 0) {
                            // AX12: on Android, the native folder picker returns a Storage
                            // Access Framework "tree" content:// URI, not a real filesystem
                            // path - and our recording code (plain QFile/MediaRecorder
                            // outputLocation) can't write through one of those directly.
                            // Convert the common case (a folder on the device's main/internal
                            // storage volume, which SAF calls "primary") back into the real
                            // path it corresponds to. There's no general API for this - it's
                            // a well-known, stable pattern for the primary volume specifically,
                            // but won't work for an actual removable SD card (different
                            // volume id), which we reject below with an explanation.
                            var match = path.match(/tree\/primary(%3A|:)(.*)$/)
                            if (match) {
                                path = "/storage/emulated/0/" + decodeURIComponent(match[2])
                            } else {
                                mainWindow.showMessageDialog(
                                    qsTr("Unsupported Folder"),
                                    qsTr("This folder can't be used directly for recording (likely an SD card or other removable storage). Please choose a folder on the device's main internal storage instead."))
                                return
                            }
                        }
                        _videoSettings.videoSavePath.rawValue = path
                    }
                }
            }

            QGCButton {
                text:       qsTr("Reset")
                visible:    _videoSettings.videoSavePath.rawValue !== ""
                onClicked:  _videoSettings.videoSavePath.rawValue = ""
            }
        }
    }
}
