import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami

// Shows the stages the audio goes through, from the app to the output.
// The first and last stage are the ends of the chain, everything in between is processing.
Flow {
    id: root

    property var stages: []

    spacing: Kirigami.Units.smallSpacing

    Repeater {
        model: root.stages

        delegate: RowLayout {
            id: stage

            required property string modelData
            required property int index

            readonly property bool isEnd: stage.index === 0 || stage.index === root.stages.length - 1

            spacing: Kirigami.Units.smallSpacing

            Rectangle {
                implicitWidth: label.implicitWidth + Kirigami.Units.largeSpacing * 2
                implicitHeight: label.implicitHeight + Kirigami.Units.smallSpacing * 2
                radius: height / 2
                color: stage.isEnd ? Qt.alpha(Kirigami.Theme.textColor, 0.08) : Qt.alpha(Kirigami.Theme.highlightColor, 0.16)
                border.width: 1
                border.color: stage.isEnd ? Qt.alpha(Kirigami.Theme.textColor, 0.2) : Qt.alpha(Kirigami.Theme.highlightColor, 0.6)

                Controls.Label {
                    id: label
                    anchors.centerIn: parent
                    text: stage.modelData
                }
            }

            Kirigami.Icon {
                visible: stage.index < root.stages.length - 1
                Layout.preferredWidth: Kirigami.Units.iconSizes.small
                Layout.preferredHeight: Kirigami.Units.iconSizes.small
                source: "go-next-symbolic"
                opacity: 0.6
            }
        }
    }
}
