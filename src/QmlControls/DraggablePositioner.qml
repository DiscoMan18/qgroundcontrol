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
import QGroundControl.Palette
import QGroundControl.ScreenTools

/// Wraps a single child item, adding a small drag handle strip above it so it can be moved
/// anywhere within dragBounds. The handle is deliberately separate from the wrapped content's
/// own click area - dragging the whole widget directly would conflict with gestures the
/// content already uses internally (e.g. long-press-to-configure on the telemetry values bar,
/// right-click-to-select on the compass panel).
///
/// The chosen position is persisted (via QGroundControl's generic global settings string
/// storage) so it's restored on the next app launch. Until the user drags it for the first
/// time, it sits at (defaultX, defaultY).
///
/// Usage:
///     DraggablePositioner {
///         settingsKey:    "FlyViewTelemetryBarPosition"
///         dragBounds:     _root
///         defaultX:       _root.width - width - _layoutMargin
///         defaultY:       _root.height - height - _layoutMargin
///         contentWidth:   telemetryBar.width
///         contentHeight:  telemetryBar.height
///
///         TelemetryValuesBar { id: telemetryBar; anchors.top: parent.top }
///     }
Item {
    id: root

    property string settingsKey:   ""      ///< Unique key this position is persisted under
    property real   defaultX:      0
    property real   defaultY:      0
    property Item   dragBounds:    parent  ///< Item whose bounds constrain dragging (usually the fly view root)
    property real   contentWidth:  0       ///< Width of the wrapped content (positioned below the handle)
    property real   contentHeight: 0       ///< Height of the wrapped content

    readonly property real _handleHeight: ScreenTools.defaultFontPixelHeight * 0.6

    width:  Math.max(contentWidth, _handleHeight * 4)
    height: contentHeight + _handleHeight

    x: defaultX
    y: defaultY

    // Re-clamp if defaultX/defaultY (i.e. screen size) changes and the user never dragged
    // this yet - keeps it glued to e.g. "bottom right corner" across orientation/size changes.
    property bool _everDragged: false
    onDefaultXChanged: if (!_everDragged) { x = defaultX }
    onDefaultYChanged: if (!_everDragged) { y = defaultY }

    // The actual wrapped content sits below the drag handle strip, horizontally centered
    // (matters when contentWidth < width, i.e. the minimum handle-width floor kicked in).
    default property alias content: contentHolder.data
    Item {
        id:             contentHolder
        anchors.top:    parent.top
        anchors.topMargin: root._handleHeight
        anchors.horizontalCenter: parent.horizontalCenter
        width:          root.contentWidth
        height:         root.contentHeight
    }

    // Small grip strip - this is the only part of the widget that initiates a drag, so
    // clicks/long-presses/right-clicks on the actual content below are completely unaffected.
    Rectangle {
        id:                 dragHandle
        anchors.top:        parent.top
        anchors.left:       parent.left
        anchors.right:      parent.right
        height:             root._handleHeight
        radius:             ScreenTools.defaultFontPixelHeight * 0.15
        color:              qgcPal.window
        border.color:       qgcPal.text
        border.width:       1
        opacity:            dragHandleMouseArea.pressed ? 0.9 : 0.5

        QGCPalette { id: qgcPal }

        Rectangle {
            anchors.centerIn:   parent
            width:              parent.width * 0.25
            height:             Math.max(2, root._handleHeight * 0.25)
            radius:             height / 2
            color:              qgcPal.text
        }

        MouseArea {
            id:             dragHandleMouseArea
            anchors.fill:   parent
            drag.target:    root
            drag.axis:      Drag.XAndYAxis
            drag.minimumX:  0
            drag.minimumY:  0
            drag.maximumX:  root.dragBounds ? Math.max(0, root.dragBounds.width - root.width) : root.x
            drag.maximumY:  root.dragBounds ? Math.max(0, root.dragBounds.height - root.height) : root.y

            onPressed:  root._everDragged = true
            onReleased: root._savePosition()
        }
    }

    Component.onCompleted: root._loadPosition()

    function _loadPosition() {
        if (settingsKey === "") {
            return
        }
        const saved = QGroundControl.loadGlobalSetting(settingsKey, "")
        if (saved === "") {
            return
        }
        const parts = saved.split(",")
        if (parts.length !== 2) {
            return
        }
        const lx = parseFloat(parts[0])
        const ly = parseFloat(parts[1])
        if (!isNaN(lx) && !isNaN(ly)) {
            _everDragged = true
            x = lx
            y = ly
        }
    }

    function _savePosition() {
        if (settingsKey === "") {
            return
        }
        QGroundControl.saveGlobalSetting(settingsKey, x + "," + y)
    }
}
