pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: detailCard

    required property color bgCard
    required property color bgSubtle
    required property color borderHairline
    required property color borderControl
    required property color textPrimary
    required property color textSecondary
    required property color textMuted
    required property color accent
    required property color accentFill
    required property color accentFillHover
    required property color dangerText
    required property color dangerBorder
    required property color dangerBgHover

    required property bool hasSelectedSession
    required property string selectedSessionGroup
    required property int selectedSessionIndex
    required property var selectedSessionEntry

    signal openRequested(string group, int sourceIndex)
    signal editRequested(string group, int sourceIndex)
    signal renameRequested(int sourceIndex, string newTitle)
    signal lockRequested(int sourceIndex, bool locked)
    signal deleteRequested(int sourceIndex)

    Layout.fillWidth: true
    Layout.preferredHeight: sessionCardCol.implicitHeight + 28
    radius: 10
    color: detailCard.bgCard
    border.width: 1
    border.color: detailCard.borderHairline

    ColumnLayout {
        id: sessionCardCol
        anchors.fill: parent
        anchors.margins: 14
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Label {
                objectName: "homeSelectedSessionTitle"
                text: detailCard.hasSelectedSession
                    ? detailCard.selectedSessionEntry.title : "选择或新建会话"
                color: detailCard.textPrimary
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }

            Rectangle {
                visible: detailCard.hasSelectedSession
                Layout.preferredHeight: 22
                Layout.preferredWidth: sessionTypeBadge.implicitWidth + 14
                radius: 6
                color: detailCard.bgSubtle
                Label {
                    id: sessionTypeBadge
                    anchors.centerIn: parent
                    text: detailCard.hasSelectedSession ? detailCard.selectedSessionEntry.type : ""
                    color: detailCard.textSecondary
                    font.pixelSize: 11
                }
            }

            Item { Layout.fillWidth: true }
        }

        Label {
            Layout.fillWidth: true
            objectName: "homeSelectedSessionType"
            visible: !detailCard.hasSelectedSession
            text: detailCard.hasSelectedSession
                ? detailCard.selectedSessionEntry.type : "从左侧列表选择最近会话继续，或直接拖入两个文件/文件夹发起比较。"
            color: detailCard.textSecondary
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: pathInfoCol.implicitHeight + 16
            radius: 8
            color: detailCard.bgSubtle

            ColumnLayout {
                id: pathInfoCol
                anchors.fill: parent
                anchors.margins: 8
                spacing: 4

                Label {
                    objectName: "homeSelectedLeftPath"
                    Layout.fillWidth: true
                    text: detailCard.hasSelectedSession && detailCard.selectedSessionEntry.leftPath
                        ? "左：" + detailCard.selectedSessionEntry.leftPath : "左：—"
                    color: detailCard.textPrimary
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                }
                Label {
                    objectName: "homeSelectedRightPath"
                    Layout.fillWidth: true
                    text: detailCard.hasSelectedSession && detailCard.selectedSessionEntry.rightPath
                        ? "右：" + detailCard.selectedSessionEntry.rightPath : "右：—"
                    color: detailCard.textPrimary
                    font.pixelSize: 12
                    elide: Text.ElideMiddle
                }
            }
        }

        RowLayout {
            spacing: 8

            Button {
                id: openSessionBtn
                objectName: "homeOpenSelectedSession"
                Layout.preferredHeight: 32
                implicitWidth: 88
                text: "打开"
                enabled: detailCard.hasSelectedSession
                    && detailCard.selectedSessionEntry.available
                activeFocusOnTab: true
                Accessible.name: "打开所选会话"
                onClicked: detailCard.openRequested(
                    detailCard.selectedSessionGroup,
                    detailCard.selectedSessionEntry.sourceIndex)

                background: Rectangle {
                    radius: 7
                    color: !openSessionBtn.enabled
                        ? detailCard.bgSubtle
                        : (openSessionBtn.hovered ? detailCard.accentFillHover : detailCard.accentFill)
                }
                contentItem: Label {
                    text: openSessionBtn.text
                    color: openSessionBtn.enabled ? "#ffffff" : detailCard.textMuted
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }

            Button {
                id: editSessionBtn
                objectName: "homeEditSelectedSession"
                Layout.preferredHeight: 32
                implicitWidth: 86
                text: "编辑"
                enabled: detailCard.hasSelectedSession
                    && detailCard.selectedSessionGroup === "saved"
                    && detailCard.selectedSessionEntry.available
                activeFocusOnTab: true
                Accessible.name: "编辑所选保存会话"
                onClicked: detailCard.editRequested(
                    detailCard.selectedSessionGroup,
                    detailCard.selectedSessionEntry.sourceIndex)
                ToolTip.visible: hovered
                ToolTip.text: enabled
                    ? "载入参数页，修改后按 Ctrl+S 保存"
                    : "请选择可用的保存会话"

                background: Rectangle {
                    radius: 7
                    color: editSessionBtn.hovered && editSessionBtn.enabled
                        ? detailCard.bgSubtle : detailCard.bgCard
                    border.width: 1
                    border.color: editSessionBtn.enabled ? detailCard.borderControl : detailCard.borderHairline
                }
                contentItem: Label {
                    text: editSessionBtn.text
                    color: editSessionBtn.enabled ? detailCard.textPrimary : detailCard.textMuted
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }

        RowLayout {
            visible: detailCard.selectedSessionGroup === "saved"
                && detailCard.hasSelectedSession
            Layout.fillWidth: true
            spacing: 8

            TextField {
                id: sessionNameEdit
                objectName: "homeSessionNameEdit"
                Layout.fillWidth: true
                Layout.preferredHeight: 32
                color: detailCard.textPrimary
                font.pixelSize: 12
                leftPadding: 10
                rightPadding: 10
                text: detailCard.hasSelectedSession
                    ? detailCard.selectedSessionEntry.title : ""
                Connections {
                    target: detailCard
                    function onSelectedSessionIndexChanged() {
                        sessionNameEdit.text = detailCard.hasSelectedSession
                            ? detailCard.selectedSessionEntry.title : ""
                    }
                    function onSelectedSessionGroupChanged() {
                        sessionNameEdit.text = detailCard.hasSelectedSession
                            ? detailCard.selectedSessionEntry.title : ""
                    }
                }
                maximumLength: 128
                Accessible.name: "保存会话名称"
                background: Rectangle {
                    radius: 7
                    color: detailCard.bgSubtle
                    border.width: sessionNameEdit.activeFocus ? 2 : 1
                    border.color: sessionNameEdit.activeFocus ? detailCard.accent : detailCard.borderControl
                }
            }
            Button {
                id: renameBtn
                objectName: "homeRenameSelectedSession"
                Layout.preferredHeight: 32
                implicitWidth: 74
                text: "重命名"
                enabled: detailCard.hasSelectedSession
                    && detailCard.selectedSessionGroup === "saved"
                    && detailCard.selectedSessionEntry.available
                    && !detailCard.selectedSessionEntry.locked
                onClicked: detailCard.renameRequested(
                    detailCard.selectedSessionEntry.sourceIndex,
                    sessionNameEdit.text)
                background: Rectangle {
                    radius: 7
                    color: renameBtn.hovered && renameBtn.enabled ? detailCard.bgSubtle : detailCard.bgCard
                    border.width: 1
                    border.color: renameBtn.enabled ? detailCard.borderControl : detailCard.borderHairline
                }
                contentItem: Label {
                    text: renameBtn.text
                    color: renameBtn.enabled ? detailCard.textPrimary : detailCard.textMuted
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
            Button {
                id: lockBtn
                objectName: "homeLockSelectedSession"
                Layout.preferredHeight: 32
                implicitWidth: 66
                text: detailCard.hasSelectedSession
                    && detailCard.selectedSessionEntry.locked ? "解锁" : "锁定"
                enabled: detailCard.hasSelectedSession
                    && detailCard.selectedSessionGroup === "saved"
                    && detailCard.selectedSessionEntry.available
                onClicked: detailCard.lockRequested(
                    detailCard.selectedSessionEntry.sourceIndex,
                    !detailCard.selectedSessionEntry.locked)
                background: Rectangle {
                    radius: 7
                    color: lockBtn.hovered && lockBtn.enabled ? detailCard.bgSubtle : detailCard.bgCard
                    border.width: 1
                    border.color: lockBtn.enabled ? detailCard.borderControl : detailCard.borderHairline
                }
                contentItem: Label {
                    text: lockBtn.text
                    color: lockBtn.enabled ? detailCard.textPrimary : detailCard.textMuted
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
            Button {
                id: deleteBtn
                objectName: "homeDeleteSelectedSession"
                Layout.preferredHeight: 32
                implicitWidth: 66
                text: "删除"
                enabled: detailCard.hasSelectedSession
                    && detailCard.selectedSessionGroup === "saved"
                    && !detailCard.selectedSessionEntry.locked
                onClicked: detailCard.deleteRequested(
                    detailCard.selectedSessionEntry.sourceIndex)
                background: Rectangle {
                    radius: 7
                    color: deleteBtn.hovered && deleteBtn.enabled ? detailCard.dangerBgHover : detailCard.bgCard
                    border.width: 1
                    border.color: deleteBtn.enabled ? detailCard.dangerBorder : detailCard.borderHairline
                }
                contentItem: Label {
                    text: deleteBtn.text
                    color: deleteBtn.enabled ? detailCard.dangerText : detailCard.textMuted
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
}
