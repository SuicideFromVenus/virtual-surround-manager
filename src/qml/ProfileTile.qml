import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// A selectable tile for choosing the output profile
Controls.AbstractButton {
    id: root

    property bool selected: false
    property string iconName: "audio-card"

    Accessible.role: Accessible.RadioButton
    Accessible.checked: root.selected

    hoverEnabled: true
    implicitWidth: Kirigami.Units.gridUnit * 7
    implicitHeight: Kirigami.Units.gridUnit * 5.5

    contentItem: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Kirigami.Icon {
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: Kirigami.Units.iconSizes.medium
            Layout.preferredHeight: Kirigami.Units.iconSizes.medium
            source: root.iconName
            isMask: true
            color: root.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
        }
        Controls.Label {
            Layout.fillWidth: true
            text: root.text
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
            font.bold: root.selected
        }
    }

    background: Rectangle {
        radius: Kirigami.Units.gridUnit * 0.5
        color: root.selected ? Qt.alpha(Kirigami.Theme.highlightColor, 0.14) : root.hovered ? Qt.alpha(Kirigami.Theme.textColor, 0.06) : "transparent"
        border.width: root.selected || root.visualFocus ? 2 : 1
        border.color: root.selected || root.visualFocus ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.2)

        Behavior on color {
            ColorAnimation {
                duration: Kirigami.Units.shortDuration
            }
        }
    }
}
