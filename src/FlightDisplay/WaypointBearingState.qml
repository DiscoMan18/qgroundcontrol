/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

import QtQuick
import QtPositioning

import QGroundControl

/// Tracks a "target waypoint" for manual FPV/instrument flying: which waypoint from the plan
/// drafted in Plan View (see globals.planViewMasterController) to show distance/bearing to.
///
/// Behavior:
///   - Starts targeting the first real waypoint after home (sequence > 0).
///   - Whenever the vehicle gets within captureRadiusMeters of the current target, auto-
///     advances to the next waypoint in sequence.
///   - setManualTarget(seq) lets the user override this (e.g. after overshooting a waypoint
///     without triggering the capture radius) - reused from the existing "Set Waypoint" map
///     tap dialog, see GuidedActionsController.qml's actionSetWaypoint handling.
///
/// A single instance of this lives in MainWindow.qml's globals, shared by both the map and
/// video screens' indicator widgets (see FlyViewWaypointBearingIndicator.qml).
QtObject {
    id: _root

    /// Mission sequence number of the currently targeted waypoint, or -1 if none set / no
    /// plan available yet.
    property int targetSequenceNumber: -1

    /// When the vehicle gets within this many meters of the current target, auto-advance to
    /// the next waypoint in the plan.
    property real captureRadiusMeters: 20

    property var _missionController: globals.planViewMasterController ? globals.planViewMasterController.missionController : null
    property var _activeVehicle:     QGroundControl.multiVehicleManager.activeVehicle

    function _itemForSequence(seq) {
        if (!_missionController || !_missionController.visualItems || seq < 0) {
            return null
        }
        const items = _missionController.visualItems
        for (var i = 0; i < items.count; i++) {
            const item = items.get(i)
            if (item.sequenceNumber === seq) {
                return item
            }
        }
        return null
    }

    /// First waypoint after home (sequence > 0) with a valid coordinate - the default initial
    /// target whenever the plan changes and we don't already have a valid one.
    function _firstTargetSequence() {
        if (!_missionController || !_missionController.visualItems) {
            return -1
        }
        const items = _missionController.visualItems
        for (var i = 0; i < items.count; i++) {
            const item = items.get(i)
            if (item.sequenceNumber > 0 && item.coordinate && item.coordinate.isValid) {
                return item.sequenceNumber
            }
        }
        return -1
    }

    /// Next waypoint in sequence after afterSeq with a valid coordinate (skips non-coordinate
    /// items like camera actions), or -1 if afterSeq was the last one.
    function _nextTargetSequence(afterSeq) {
        if (!_missionController || !_missionController.visualItems) {
            return -1
        }
        const items = _missionController.visualItems
        var foundCurrent = false
        for (var i = 0; i < items.count; i++) {
            const item = items.get(i)
            if (foundCurrent && item.coordinate && item.coordinate.isValid) {
                return item.sequenceNumber
            }
            if (item.sequenceNumber === afterSeq) {
                foundCurrent = true
            }
        }
        return -1
    }

    readonly property var  targetItem:       _itemForSequence(targetSequenceNumber)
    readonly property var  targetCoordinate: targetItem ? targetItem.coordinate : undefined
    readonly property bool hasTarget:        targetItem !== null && targetCoordinate !== undefined && targetCoordinate.isValid

    readonly property real distanceMeters: (hasTarget && _activeVehicle) ? _activeVehicle.coordinate.distanceTo(targetCoordinate) : NaN
    readonly property real bearingDegrees: (hasTarget && _activeVehicle) ? _activeVehicle.coordinate.azimuthTo(targetCoordinate) : NaN

    /// Call when the user manually picks a waypoint (e.g. confirming the "Set Waypoint" map
    /// tap dialog) - re-targets the indicator to that waypoint.
    function setManualTarget(seq) {
        targetSequenceNumber = seq
    }

    // Whenever the plan changes and we don't have a valid target, pick the first waypoint.
    onTargetItemChanged: {
        if (!targetItem) {
            const first = _firstTargetSequence()
            if (first !== -1 && first !== targetSequenceNumber) {
                targetSequenceNumber = first
            }
        }
    }

    // Auto-advance: every time the vehicle's position updates, check the capture radius.
    property Connections _captureWatcher: Connections {
        target: _activeVehicle
        function onCoordinateChanged() {
            if (_root.hasTarget && !isNaN(_root.distanceMeters) && _root.distanceMeters < _root.captureRadiusMeters) {
                const next = _root._nextTargetSequence(_root.targetSequenceNumber)
                if (next !== -1) {
                    _root.targetSequenceNumber = next
                }
            }
        }
    }
}
