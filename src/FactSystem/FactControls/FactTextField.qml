import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

import QGroundControl.FactSystem
import QGroundControl.Palette
import QGroundControl.Controls
import QGroundControl.ScreenTools

QGCTextField {
    id:                 control
    unitsLabel:         fact ? fact.units : ""
    showUnits:          true
    showHelp:           false
    numericValuesOnly:  fact && !fact.typeIsString

    // AX12: text: was a live/reactive binding directly to fact.valueString, which on this
    // Qt/Android build fights the user's own typed input - the displayed digits never
    // visually updated while typing (the cursor still advanced, but the shown text kept
    // getting reset back), even though the value that eventually got committed on confirm
    // was correct (since _onEditingFinished() reads the internal TextInput buffer directly,
    // not this display binding). Guarding the binding to only apply when the field doesn't
    // have focus (i.e. isn't actively being edited) lets typed input display normally while
    // editing, while still correctly refreshing to the fact's current value the rest of the
    // time (e.g. if something else changes it, or right when the field is first shown).
    Binding on text {
        value: fact ? fact.valueString : ""
        when: !control.activeFocus
    }

    signal updated()

    property Fact fact: null

    onEditingFinished: _onEditingFinished()
    
    function _onEditingFinished() {
        var errorString = fact.validate(text, false /* convertOnly */)
        if (errorString === "") {
            clearValidationError()
            fact.value = text
            control.updated()
        } else {
            showValidationError(errorString, fact.valueString)
        }
    }

    onHelpClicked: helpDialogComponent.createObject(mainWindow).open()

    Component {
        id: helpDialogComponent

        ParameterEditorDialog {
            title:          qsTr("Value Details")
            fact:           control.fact
        }
    }
}
