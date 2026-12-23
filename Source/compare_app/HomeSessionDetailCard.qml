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
    required property color accentForeground
    required property color dangerText
    required property color dangerBorder
    required property color dangerBgHover

    required property bool hasSelectedSession
    required property string selectedSessionGroup
    required property int selectedSessionIndex
    required property var selectedSessionEntry

    readonly property var entry: detailCard.hasSelectedSession && detailCard.selectedSessionEntry
        ? detailCard.selectedSessionEntry : null

    signal openRequested(string group, int sourceIndex)
    signal editRequested(string group, int sourceIndex)
    signal renameRequested(int sourceIndex, string newTitle)
    signal lockRequested(int sourceIndex, bool locked)
    signal deleteRequested(int sourceIndex)

    Layout.fillWidth: true
    Layout.preferredHeight: sessionCardCol.implicitHeight + 24
    radius: 13
    color: detailCard.bgCard
    border.width: 1
    border.color: detailCard.borderHairline

    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
    Behavior on border.color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }

    ColumnLayout {
        id: sessionCardCol
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        RowLayout {
            Layout.fillWidth: true
            spacing: 14

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        objectName: "homeSelectedSessionTitle"
                        text: detailCard.entry ? detailCard.entry.title : "选择或新建会话"
                        color: detailCard.textPrimary
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        visible: detailCard.entry !== null
                        Layout.preferredHeight: 20
                        Layout.preferredWidth: sessionTypeBadge.implicitWidth + 14
                        radius: 6
                        color: detailCard.bgSubtle
                        Label {
                            id: sessionTypeBadge
                            anchors.centerIn: parent
                            text: detailCard.entry ? detailCard.entry.type : ""
                            color: detailCard.textSecondary
                            font.pixelSize: 11
                        }
                    }

                    Item { Layout.fillWidth: true }
                }

                Label {
                    Layout.fillWidth: true
                    objectName: "homeSelectedSessionType"
                    visible: detailCard.entry === null
                    text: detailCard.entry
                        ? detailCard.entry.type : "从左侧列表选择最近会话继续，或直接拖入两个文件/文件夹发起比较。"
                    color: detailCard.textSecondary
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }

                ColumnLayout {
                    visible: detailCard.entry !== null
                    Layout.fillWidth: true
                    spacing: 2

                    Label {
                        objectName: "homeSelectedLeftPath"
                        Layout.fillWidth: true
                        text: detailCard.entry && detailCard.entry.leftPath
                            ? "左：" + detailCard.entry.leftPath : "左：—"
                        color: detailCard.textSecondary
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                    }
                    Label {
                        objectName: "homeSelectedRightPath"
                        Layout.fillWidth: true
                        text: detailCard.entry && detailCard.entry.rightPath
                            ? "右：" + detailCard.entry.rightPath : "右：—"
                        color: detailCard.textSecondary
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                    }
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignVCenter
                spacing: 8

                Button {
                    id: openSessionBtn
                    objectName: "homeOpenSelectedSession"
                    Layout.preferredHeight: 32
                    implicitWidth: 84
                    text: "打开"
                    enabled: detailCard.entry !== null && Boolean(detailCard.entry.available)
                    activeFocusOnTab: true
                    Accessible.name: "打开所选会话"
                    onClicked: {
                        if (detailCard.entry) {
                            detailCard.openRequested(
                                detailCard.selectedSessionGroup,
                                detailCard.entry.sourceIndex)
                        }
                    }

                    background: Rectangle {
                        radius: 8
                        color: !openSessionBtn.enabled
                            ? detailCard.bgSubtle
                            : (openSessionBtn.hovered ? detailCard.accentFillHover : detailCard.accentFill)
                        Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
                    }
                    contentItem: Label {
                        text: openSessionBtn.text
                        color: openSessionBtn.enabled ? detailCard.accentForeground : detailCard.textMuted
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
                    implicitWidth: 74
                    text: "编辑"
                    visible: detailCard.selectedSessionGroup === "saved" || detailCard.entry === null
                    enabled: detailCard.entry !== null
                        && detailCard.selectedSessionGroup === "saved"
                        && Boolean(detailCard.entry.available)
                    activeFocusOnTab: true
                    Accessible.name: "编辑所选保存会话"
                    onClicked: {
                        if (detailCard.entry) {
                            detailCard.editRequested(
                                detailCard.selectedSessionGroup,
                                detailCard.entry.sourceIndex)
                        }
                    }
                    ToolTip.visible: hovered
                    ToolTip.text: enabled
                        ? "载入参数页，修改后按 Ctrl+S 保存"
                        : "请选择可用的保存会话"

                    background: Rectangle {
                        radius: 8
                        color: editSessionBtn.hovered && editSessionBtn.enabled
                            ? detailCard.bgSubtle : detailCard.bgCard
                        border.width: 1
                        border.color: editSessionBtn.enabled ? detailCard.borderControl : detailCard.borderHairline
                        Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
                        Behavior on border.color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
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
        }

        RowLayout {
            visible: detailCard.selectedSessionGroup === "saved"
                && detailCard.entry !== null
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
                text: detailCard.entry ? detailCard.entry.title : ""
                Connections {
                    target: detailCard
                    function onSelectedSessionIndexChanged() {
                        sessionNameEdit.text = detailCard.entry ? detailCard.entry.title : ""
                    }
                    function onSelectedSessionGroupChanged() {
                        sessionNameEdit.text = detailCard.entry ? detailCard.entry.title : ""
                    }
                }
                maximumLength: 128
                Accessible.name: "保存会话名称"
                background: Rectangle {
                    radius: 6
                    color: detailCard.bgSubtle
                    border.width: sessionNameEdit.activeFocus ? 1.5 : 1
                    border.color: sessionNameEdit.activeFocus ? detailCard.accent : detailCard.borderControl
                    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
                    Behavior on border.color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
                }
            }
            Button {
                id: renameBtn
                objectName: "homeRenameSelectedSession"
                Layout.preferredHeight: 32
                implicitWidth: 74
                text: "重命名"
                enabled: detailCard.entry !== null
                    && detailCard.selectedSessionGroup === "saved"
                    && Boolean(detailCard.entry.available)
                    && !detailCard.entry.locked
                onClicked: {
                    if (detailCard.entry) {
                        detailCard.renameRequested(
                            detailCard.entry.sourceIndex,
                            sessionNameEdit.text)
                    }
                }
                background: Rectangle {
                    radius: 6
                    color: renameBtn.hovered && renameBtn.enabled ? detailCard.bgSubtle : detailCard.bgCard
                    border.width: 1
                    border.color: renameBtn.enabled ? detailCard.borderControl : detailCard.borderHairline
                    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
                    Behavior on border.color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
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
                text: detailCard.entry && detailCard.entry.locked ? "解锁" : "锁定"
                enabled: detailCard.entry !== null
                    && detailCard.selectedSessionGroup === "saved"
                    && Boolean(detailCard.entry.available)
                onClicked: {
                    if (detailCard.entry) {
                        detailCard.lockRequested(
                            detailCard.entry.sourceIndex,
                            !detailCard.entry.locked)
                    }
                }
                background: Rectangle {
                    radius: 6
                    color: lockBtn.hovered && lockBtn.enabled ? detailCard.bgSubtle : detailCard.bgCard
                    border.width: 1
                    border.color: lockBtn.enabled ? detailCard.borderControl : detailCard.borderHairline
                    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
                    Behavior on border.color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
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
                enabled: detailCard.entry !== null
                    && detailCard.selectedSessionGroup === "saved"
                    && !detailCard.entry.locked
                onClicked: {
                    if (detailCard.entry) {
                        detailCard.deleteRequested(detailCard.entry.sourceIndex)
                    }
                }
                background: Rectangle {
                    radius: 6
                    color: deleteBtn.hovered && deleteBtn.enabled ? detailCard.dangerBgHover : detailCard.bgCard
                    border.width: 1
                    border.color: deleteBtn.enabled ? detailCard.dangerBorder : detailCard.borderHairline
                    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
                    Behavior on border.color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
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
