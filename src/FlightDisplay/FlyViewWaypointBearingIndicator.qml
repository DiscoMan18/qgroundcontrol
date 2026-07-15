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

/// Shows distance and bearing to the current target waypoint (see WaypointBearingState.qml
/// for the tracking/auto-advance logic) - a simple instrument for staying on course while
/// manually flying FPV/by-instruments along a drafted plan. Draggable (via DraggablePositioner)
/// and, like VehicleWarnings/the record button, deliberately NOT gated by mainWindowIsMap so
/// it's usable on both the map and video screens.
DraggablePositioner {
    id:             _root
    settingsKey:    "FlyViewWaypointBearingIndicatorPosition"
    dragBounds:     dragBoundsItem

    property var    dragBoundsItem
    property var    _state: globals.waypointBearingState

    visible:        _state.hasTarget
    contentWidth:   contentRow.width  + _margin * 2
    contentHeight:  contentRow.height + _margin * 2

    property real _margin: ScreenTools.defaultFontPixelWidth * 1.25

    function _distanceStr() {
        const d = _state.distanceMeters
        if (isNaN(d)) {
            return "--"
        }
        return d >= 1000 ? (d / 1000).toFixed(2) + " km" : Math.round(d) + " m"
    }

    function _bearingStr() {
        const b = _state.bearingDegrees
        if (isNaN(b)) {
            return "--"
        }
        return Math.round((b + 360) % 360) + "\u00B0"
    }

    Rectangle {
        anchors.fill:   parent
        radius:         height / 2
        color:          "black"
        opacity:        0.65
    }

    Row {
        id:                 contentRow
        anchors.centerIn:   parent
        spacing:            ScreenTools.defaultFontPixelWidth * 0.75

        // Arrow rotated to point toward the target relative to due-north-up map orientation.
        // (Not vehicle-heading-relative - this is a simple course indicator, not a full HSI.)
        QGCLabel {
            anchors.verticalCenter: parent.verticalCenter
            font.pointSize: ScreenTools.mediumFontPointSize
            color:          "white"
            text:           "\u2191"
            rotation:       isNaN(_state.bearingDegrees) ? 0 : _state.bearingDegrees
        }

        QGCLabel {
            anchors.verticalCenter: parent.verticalCenter
            font.pointSize: ScreenTools.mediumFontPointSize
            color:          "white"
            text:           _state.hasTarget
                                ? qsTr("WP%1: %2, %3").arg(_state.targetSequenceNumber).arg(_root._distanceStr()).arg(_root._bearingStr())
                                : ""
        }
    }
}
