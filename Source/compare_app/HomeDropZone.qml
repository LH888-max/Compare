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
    required property color textPrimary
    required property color textSecondary
    required property string iconAccentHex

    signal urlsDropped(var urls)

    Layout.fillWidth: true
    Layout.preferredHeight: 92
    radius: 12
    color: homeDropArea.containsDrag ? dropZone.bgPillActive : dropZone.bgCard

    Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutCubic } }

    Canvas {
        id: dashedBorder
        anchors.fill: parent
        property color strokeColor: homeDropArea.containsDrag ? dropZone.accent : dropZone.borderControl
        property real strokeWidth: homeDropArea.containsDrag ? 2.0 : 1.25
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
            ctx.setLineDash([6, 4])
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
        anchors.centerIn: parent
        spacing: 16

        Rectangle {
            Layout.preferredWidth: 40
            Layout.preferredHeight: 40
            radius: 10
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
            spacing: 4
            Label {
                text: "拖放两个文件或两个文件夹立即开始比较"
                color: homeDropArea.containsDrag ? dropZone.accent : dropZone.textPrimary
                font.pixelSize: 14
                font.weight: Font.DemiBold
            }
            Label {
                text: "自动识别文本、文件夹、表格、图片、归档或二进制类型 · 按 Ctrl+K 唤出全局命令面板"
                color: dropZone.textSecondary
                font.pixelSize: 12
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
