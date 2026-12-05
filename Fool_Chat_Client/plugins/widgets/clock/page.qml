import QtQuick 2.15
import QtQuick.Layouts 1.15

// 时钟面板：演示 widget 插件能力（nav-page 挂载点）
//
// 布局与内置页一致：左上角标题 + 副标题，内容区用半透明卡片。
// 根节点透明让壁纸透上来，卡片背板保证文字在任意壁纸上都可读。
Item {
    id: root

    property date nowTime: new Date()

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: col.implicitHeight + 64
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: col
            width: Math.min(parent.width - 96, 720)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 32
            spacing: 16

            // ================= 页面标题 =================
            ColumnLayout {
                spacing: 2

                Text {
                    text: "时钟"
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    color: bridge.textColor
                }
                Text {
                    text: Qt.formatDate(root.nowTime, "yyyy年MM月dd日 dddd")
                    font.pixelSize: 12
                    color: bridge.textSecondary
                }
            }

            // ================= 时钟卡片 =================
            Rectangle {
                Layout.fillWidth: true
                radius: 16
                color: bridge.dark ? Qt.rgba(0.10, 0.10, 0.11, 0.75)
                                   : Qt.rgba(1, 1, 1, 0.85)
                border.color: bridge.borderColor
                border.width: 1
                implicitHeight: clockCol.implicitHeight + 64

                ColumnLayout {
                    id: clockCol
                    anchors.centerIn: parent
                    width: parent.width - 48
                    spacing: 14

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: Qt.formatTime(root.nowTime, "hh:mm:ss")
                        font.pixelSize: 88
                        font.weight: Font.Light
                        color: bridge.textColor
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: Qt.formatDate(root.nowTime, "yyyy年MM月dd日 dddd")
                        font.pixelSize: 15
                        color: bridge.textSecondary
                    }
                }
            }

            // ================= 信息卡片 =================
            Rectangle {
                Layout.fillWidth: true
                radius: 16
                color: bridge.dark ? Qt.rgba(0.10, 0.10, 0.11, 0.75)
                                   : Qt.rgba(1, 1, 1, 0.85)
                border.color: bridge.borderColor
                border.width: 1
                implicitHeight: infoCol.implicitHeight + 40

                ColumnLayout {
                    id: infoCol
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 14

                    Text {
                        text: "当前信息"
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: bridge.textColor
                    }

                    Repeater {
                        model: [
                            { label: "登录用户",
                              value: bridge.userName.length > 0 ? bridge.userName : "未登录" },
                            { label: "当前主题",
                              value: bridge.dark ? "深色" : "浅色" }
                        ]
                        RowLayout {
                            Layout.fillWidth: true
                            Text {
                                text: modelData.label
                                font.pixelSize: 13
                                color: bridge.textSecondary
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: modelData.value
                                font.pixelSize: 15
                                color: bridge.textColor
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: bridge.borderColor
                        opacity: 0.6
                    }

                    // 自绘按钮：走主题主色，和天气页刷新按钮一致
                    Rectangle {
                        Layout.preferredWidth: 108
                        Layout.preferredHeight: 34
                        Layout.alignment: Qt.AlignRight
                        radius: 8
                        color: bridge.primary

                        Text {
                            anchors.centerIn: parent
                            text: "打个招呼"
                            font.pixelSize: 13
                            color: bridge.dark ? "#1A1A1A" : "#FFFFFF"
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                bridge.log("时钟插件按钮点击")
                                bridge.toast("来自 QML 插件的问候")
                            }
                        }
                    }
                }
            }

            Item { Layout.preferredHeight: 8 }
        }
    }

    Timer {
        interval: 1000
        running: true
        repeat: true
        onTriggered: root.nowTime = new Date()
    }
}
