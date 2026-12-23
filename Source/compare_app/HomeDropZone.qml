pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: dropZone
    objectName: "homeDropHint"

    required property color bgCard
    required property color bgPillActive
    required property color borderControl
    required property color accent
    required property color accentFill
    required property color accentFillHover
    required property color accentForeground
    required property color textPrimary
    required property color textSecondary
    required property string iconAccentHex

    signal urlsDropped(var urls)
    signal quickStartRequested()

    Layout.fillWidth: true
    Layout.preferredHeight: 82
    radius: 13
    color: homeDropArea.containsDrag ? dropZone.bgPillActive : dropZone.bgCard

    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }

    Canvas {
        id: dashedBorder
        anchors.fill: parent
        property color strokeColor: homeDropArea.containsDrag ? dropZone.accent : dropZone.borderControl
        property real strokeWidth: homeDropArea.containsDrag ? 2.0 : 1.0
        onStrokeColorChanged: requestPaint()
        onStrokeWidthChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.save()
            ctx.strokeStyle = "rgba("
                + Math.round(strokeColor.r * 255) + ", "
                + Math.round(strokeColor.g * 255) + ", "
                + Math.round(strokeColor.b * 255) + ", "
                + strokeColor.a.toFixed(3) + ")"
            ctx.lineWidth = strokeWidth
            ctx.setLineDash([6, 5])
            const r = 12
            const pad = strokeWidth
            const w = Math.max(0, width - pad * 2)
            const h = Math.max(0, height - pad * 2)
            ctx.beginPath()
            ctx.moveTo(pad + r, pad)
            ctx.lineTo(pad + w - r, pad)
            ctx.arcTo(pad + w, pad, pad + w, pad + r, r)
            ctx.lineTo(pad + w, pad + h - r)
            ctx.arcTo(pad + w, pad + h, pad + w - r, pad + h, r)
            ctx.lineTo(pad + r, pad + h)
            ctx.arcTo(pad, pad + h, pad, pad + h - r, r)
            ctx.lineTo(pad, pad + r)
            ctx.arcTo(pad, pad, pad + r, pad, r)
            ctx.closePath()
            ctx.stroke()
            ctx.restore()
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        spacing: 16

        Rectangle {
            Layout.preferredWidth: 44
            Layout.preferredHeight: 44
            radius: 12
            color: dropZone.bgPillActive
            Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }
            Image {
                anchors.centerIn: parent
                width: 20
                height: 20
                source: "image://themeicon/upload/" + dropZone.iconAccentHex
                sourceSize.width: 40
                sourceSize.height: 40
                smooth: true
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Label {
                Layout.fillWidth: true
                text: "拖放两个文件或文件夹即可开始比较"
                color: homeDropArea.containsDrag ? dropZone.accent : dropZone.textPrimary
                font.pixelSize: 14
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                text: "自动识别文本、文件夹、表格、图像、归档与二进制格式 · Ctrl+K 唤出命令面板"
                color: dropZone.textSecondary
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }

        Button {
            id: quickStartBtn
            objectName: "homeDropQuickStartButton"
            Layout.preferredHeight: 32
            implicitWidth: quickStartLabel.implicitWidth + 28
            activeFocusOnTab: true
            Accessible.name: "快速开始比较"
            onClicked: dropZone.quickStartRequested()

            background: Rectangle {
                radius: 8
                color: quickStartBtn.hovered ? dropZone.accentFillHover : dropZone.accentFill
                Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
            }
            contentItem: Label {
                id: quickStartLabel
                text: "快速命令  Ctrl+K"
                color: dropZone.accentForeground
                font.pixelSize: 12
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    DropArea {
        id: homeDropArea
        anchors.fill: parent
        onEntered: drag => {
            if (drag.hasUrls) drag.acceptProposedAction()
            else drag.accepted = false
        }
        onDropped: drop => {
            if (drop.hasUrls) {
                dropZone.urlsDropped(drop.urls)
                drop.acceptProposedAction()
            }
        }
    }
}
