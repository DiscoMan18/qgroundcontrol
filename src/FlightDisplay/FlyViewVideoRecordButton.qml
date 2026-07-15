/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

import QtQuick

import QGroundControl
import QGroundControl.Controls
import QGroundControl.ScreenTools
import QGroundControl.Palette

/// Manual video record start/stop button. VideoManager already has full record support
/// (startRecording()/stopRecording()/recording), but this fork's UI never had a button wired
/// up to it - the only pre-existing caller was the MAVLink camera-protocol simulated camera
/// path, which doesn't apply to a plain UVC/HDMI-in source. Deliberately NOT gated by
/// _showFlightUI (same reasoning as VehicleWarnings) so it stays reachable even when true
/// fullscreen video mode hides the rest of the flight UI - that's exactly when you'd want to
/// start/stop a recording. IS however gated to only the video screen (mainWindowIsMap must be
/// explicitly passed in by whoever instantiates this - see FlyView.qml).
Item {
    id: _root

    property bool mainWindowIsMap: false

    readonly property bool _recording: QGroundControl.videoManager.recording

    visible:        QGroundControl.videoManager.hasVideo && !mainWindowIsMap
    width:          contentRow.width  + _margin * 2
    height:         contentRow.height + _margin * 2

    property real _margin: ScreenTools.defaultFontPixelWidth * 1.25
    property int  _elapsedSeconds: 0

    Connections {
        target: QGroundControl.videoManager
        function onRecordingChanged() {
            if (QGroundControl.videoManager.recording) {
                _elapsedSeconds = 0
            }
        }
    }

    Timer {
        interval:   1000
        running:    _recording
        repeat:     true
        onTriggered: _elapsedSeconds += 1
    }

    // If a start was requested but recording hasn't actually kicked in shortly after, show
    // diagnostics instead of silently doing nothing - startRecording() has failure paths
    // (no ready video receiver, no save path, etc) that don't otherwise surface to the user.
    Timer {
        id:         startFailureCheckTimer
        interval:   1500
        running:    false
        repeat:     false
        onTriggered: {
            if (!_recording) {
                QGroundControl.videoManager.showRecordingDiagnostics()
            }
        }
    }

    function _elapsedTimeStr() {
        const h = Math.floor(_elapsedSeconds / 3600)
        const m = Math.floor((_elapsedSeconds % 3600) / 60)
        const s = _elapsedSeconds % 60
        function pad(n) { return (n < 10 ? "0" : "") + n }
        return h > 0 ? (pad(h) + ":" + pad(m) + ":" + pad(s)) : (pad(m) + ":" + pad(s))
    }

    Rectangle {
        anchors.fill:   parent
        radius:         height / 2
        color:          "black"
        opacity:        0.65
    }

    Row {
        id:             contentRow
        anchors.centerIn: parent
        spacing:        ScreenTools.defaultFontPixelWidth * 0.75

        Rectangle {
            id:                     recordIcon
            width:                  ScreenTools.defaultFontPixelHeight * 1.1
            height:                 width
            anchors.verticalCenter: parent.verticalCenter
            color:                  "red"
            radius:                 _recording ? 0 : (width / 2)
        }

        QGCLabel {
            anchors.verticalCenter: parent.verticalCenter
            font.pointSize: ScreenTools.mediumFontPointSize
            color:      "white"
            text:       _recording ? _root._elapsedTimeStr() : qsTr("Record")
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            if (_recording) {
                QGroundControl.videoManager.stopRecording()
            } else {
                QGroundControl.videoManager.startRecording()
                startFailureCheckTimer.restart()
            }
        }
    }
}
