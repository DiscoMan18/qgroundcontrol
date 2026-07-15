/****************************************************************************
 *
 * (c) 2009-2026 QGROUNDCONTROL PROJECT <http://www.qgroundcontrol.org>
 *
 * QGroundControl is licensed according to the terms in the file
 * COPYING.md in the root of the source code directory.
 *
 ****************************************************************************/

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import QGroundControl.ScreenTools
import QGroundControl.Palette

ColumnLayout {
    spacing: _rowSpacing

    function saveSettings() {
        // No need
    }

    QGCLabel {
        Layout.preferredWidth: _secondColumnWidth
        Layout.fillWidth:       true
        font.pointSize:         ScreenTools.smallFontPointSize
        wrapMode:               Text.WordWrap
        text:                   qsTr("Native CRSF (Crossfire/ExpressLRS) telemetry. Decodes GPS, battery, attitude, vario, altitude, flight mode, and link statistics directly from a raw CRSF stream - no MAVLink required from the vehicle side.")
    }

    GridLayout {
        columns:        2
        rowSpacing:     _rowSpacing
        columnSpacing:  _colSpacing

        QGCLabel { text: qsTr("Transport") }
        QGCComboBox {
            id:                     transportCombo
            Layout.preferredWidth:  _secondColumnWidth
            model:                  [ qsTr("Serial"), qsTr("UDP") ]
            currentIndex:           subEditConfig.transportType

            onActivated: (index) => { subEditConfig.transportType = index }
        }
    }

    GridLayout {
        columns:        2
        rowSpacing:     _rowSpacing
        columnSpacing:  _colSpacing
        visible:        subEditConfig.transportType === 0 /* Serial */

        QGCLabel { text: qsTr("Serial Port") }
        QGCComboBox {
            id:                     commPortCombo
            Layout.preferredWidth:  _secondColumnWidth
            enabled:                QGroundControl.linkManager.serialPorts.length > 0

            onActivated: (index) => {
                if (index != -1) {
                    if (index >= QGroundControl.linkManager.serialPortStrings.length) {
                        subEditConfig.portName = commPortCombo.textAt(index)
                    } else {
                        subEditConfig.portName = QGroundControl.linkManager.serialPorts[index]
                    }
                }
            }

            Component.onCompleted: {
                var index = -1
                var serialPorts = [ ]
                if (QGroundControl.linkManager.serialPortStrings.length !== 0) {
                    for (var i = 0; i < QGroundControl.linkManager.serialPortStrings.length; i++) {
                        serialPorts.push(QGroundControl.linkManager.serialPortStrings[i])
                    }
                }
                index = serialPorts.indexOf(subEditConfig.portName)
                if (index === -1) {
                    serialPorts.push(subEditConfig.portName)
                    index = serialPorts.indexOf(subEditConfig.portName)
                }
                commPortCombo.model = serialPorts
                commPortCombo.currentIndex = index
            }
        }

        QGCLabel { text: qsTr("Baud Rate") }
        QGCTextField {
            id:                     baudField
            Layout.preferredWidth:  _secondColumnWidth
            text:                   subEditConfig.baud.toString()
            inputMethodHints:       Qt.ImhFormattedNumbersOnly
            validator:              IntValidator { bottom: 1200; top: 2000000 }
            onEditingFinished:      subEditConfig.baud = parseInt(baudField.text)
        }
    }

    GridLayout {
        columns:        2
        rowSpacing:     _rowSpacing
        columnSpacing:  _colSpacing
        visible:        subEditConfig.transportType === 1 /* Udp */

        QGCLabel { text: qsTr("Listen Port") }
        QGCTextField {
            id:                     udpPortField
            Layout.preferredWidth:  _secondColumnWidth
            text:                   subEditConfig.udpListenPort.toString()
            inputMethodHints:       Qt.ImhFormattedNumbersOnly
            validator:              IntValidator { bottom: 1; top: 65535 }
            onEditingFinished:      subEditConfig.udpListenPort = parseInt(udpPortField.text)
        }
    }
}
