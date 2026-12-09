import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// The on/off control. The icon badge shows what the audio is currently set up for.
Rectangle {
    id: root

    property bool active: false
    property bool canToggle: true
    property string iconName: "audio-card"
    property string title
    property string subtitle

    signal toggled(bool checked)

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false

    implicitHeight: layout.implicitHeight + Kirigami.Units.largeSpacing * 2
    radius: Kirigami.Units.gridUnit * 0.75
    color: Kirigami.Theme.backgroundColor
    border.width: root.active ? 2 : 1
    border.color: root.active ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.2)

    Behavior on border.color {
        ColorAnimation {
            duration: Kirigami.Units.shortDuration
        }
    }

    RowLayout {
        id: layout
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.largeSpacing

        Rectangle {
            Layout.preferredWidth: Kirigami.Units.iconSizes.large + Kirigami.Units.largeSpacing
            Layout.preferredHeight: Layout.preferredWidth
            radius: width / 2
            color: root.active ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.1)

            Behavior on color {
                ColorAnimation {
                    duration: Kirigami.Units.shortDuration
                }
            }

            Kirigami.Icon {
                anchors.centerIn: parent
                width: Kirigami.Units.iconSizes.medium
                height: width
                source: root.iconName
                isMask: true
                color: root.active ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            Kirigami.Heading {
                Layout.fillWidth: true
                level: 2
                text: root.title
                elide: Text.ElideRight
            }
            Controls.Label {
                Layout.fillWidth: true
                text: root.subtitle
                wrapMode: Text.WordWrap
                opacity: 0.7
            }

            // Clicking the text toggles too, not only the switch
            TapHandler {
                enabled: root.canToggle
                onTapped: root.toggled(!root.active)
            }
        }

        Controls.Switch {
            checked: root.active
            enabled: root.canToggle
            onToggled: root.toggled(checked)
            Accessible.name: root.title
        }
    }
}
