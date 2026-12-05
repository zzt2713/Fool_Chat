# FoolChat 插件开发指南

> 面向第一次写插件的人 / AI。
> 接口细节见 `plugin-api-reference.md`，本文讲**能做什么、怎么写、注意什么**。
>
> 最后更新：2026-12-05 · 宿主版本 1.0.0

---

## 一、插件是什么

FoolChat 的插件是一个**目录**，里面至少有一个 `manifest.json`，声明"我是谁、我是什么类型、我做什么"。

宿主启动时扫描 **`<FoolChat 安装目录>/plugins/`**（含子目录），读每个 `manifest.json` 注册插件。
**不用重新编译主程序**，放进去、启用，就能用。

> **`plugins/` 就在 FoolChat 程序目录下**，和 `FoolChat.exe`、`config.ini` 同级。
> 开发调试时它可能位于构建输出目录（如 `build/.../bin/plugins/`），
> 但用户安装后统一是 `C:/Program Files/FoolChat/plugins/`。
> 不确定具体位置时，**设置 → 数据 → 插件目录**里有「打开」按钮可直接跳转
> （该行需开启开发者模式）。

```
FoolChat/plugins/
└─ com.你的名字.类型.插件名/     ← 目录名 = id
   ├─ manifest.json             ← 必须有
   ├─ icon.png                  ← 可选，卡片图标
   └─ （入口文件，视类型而定）
```

---

## 二、能做什么样的插件

**十二种类型**，分四类能力。

### A. 纯外观类（不执行代码，最安全）

| 类型 | 做什么 | 例子 |
|---|---|---|
| `theme` | 换整套配色（43 个颜色槽位） | 海洋蓝、森林绿 |
| `bubble-style` | 改聊天气泡的样子 | 玻璃气泡、纸质气泡 |
| `wallpaper` | 提供壁纸图片接口 | 随机风景、随机二次元 |

**特点**：只写 JSON，宿主渲染。改外观不用重启。

### B. 页面类（扩展界面）

| 类型 | 做什么 | 难度 |
|---|---|---|
| `widget` | **用 QML 画完整页面**，挂到导航栏 | ⭐⭐⭐ |
| `page-data` | 只给 JSON，宿主渲染成列表页 | ⭐ |
| `page` | 控制内置页面显隐（只对官方有意义） | ⭐ |

**`widget` 是最强的**：能做时间面板、天气、笔记、待办、图表……任何界面。

而且**能读写应用数据与本地存储**（通过 `bridge`，需在 `permissions` 声明）：

| 能做 | 用什么 |
|---|---|
| 显示好友列表 / 在线状态 | `bridge.getFriends()` |
| 显示当前聊天内容 | `bridge.getCurrentChat()` |
| 从页面发消息 | `bridge.sendMessage(uid, text)` |
| 查本地歌单/消息 | `bridge.queryDb(sql)` |
| **保存用户数据**（待办、笔记、设置） | `bridge.saveData` / `loadData` |

所以「待办清单」「笔记」「好友管理」这类插件是**真正可做**的——数据会存到
插件目录的 `data.json` 里，重启不丢。

### C. 功能类（执行 Lua 脚本）

| 类型 | 做什么 | 例子 |
|---|---|---|
| `lua-tool` | **给 AI 助手加一个能力** | 查天气、发消息、统计好友 |
| `event-hook` | **响应应用事件**（收到消息、好友上线） | 消息日志、自动提醒 |
| `message-filter` | 拦截/改写收到的消息 | 敏感词过滤、自动回复 |

**`lua-tool` 是让 AI 帮你干活的核心**：写个 Lua 函数，用户在聊天框里说一句话，AI 就会调用你的工具。

### D. 配置类（不改代码只改行为）

| 类型 | 做什么 |
|---|---|
| `shortcut` | 声明按键 → 已有动作的映射 |
| `notify-rule` | 免打扰时段 + 关键词白名单 |
| `sticker` | 自定义表情包文件夹 |

---

## 三、manifest.json 完整格式

```json
{
  "id": "com.zzt.widget.weather",
  "name": "天气",
  "version": "1.0.0",
  "author": "zzt",
  "description": "查看当前天气与未来走势",
  "homepage": "https://github.com/yourname/foolchat-weather",
  "type": "widget",
  "entry": "page.qml",
  "icon": "icon.png",
  "minAppVersion": "1.0.0",
  "builtin": false,
  "defaultEnabled": false
}
```

### 字段说明

| 字段 | 必填 | 说明 |
|---|---|---|
| `id` | ✅ | **`com.<作者>.<类型>.<插件名>`**，全小写，全局唯一 |
| `name` | ✅ | 插件中心显示名 |
| `type` | ✅ | 十二种之一 |
| `version` | — | `1.0.0` 这种格式，仅展示 |
| `author` | — | **作者名**，会显示在卡片上 |
| `description` | — | 一句话描述，卡片显示 |
| `homepage` | — | **仓库/主页链接**（可选），鼠标悬停卡片时显示 |
| `entry` | 视类型 | 入口文件相对路径 |
| `icon` | — | 卡片图标，推荐 96×96 PNG |
| `minAppVersion` | — | 宿主最低版本，低于则拒绝加载 |
| `builtin` | — | **第三方必须 `false`** |
| `defaultEnabled` | — | **第三方必须 `false`**（用户主动启用才加载） |
| `permissions` | — | 仅 `lua-tool` 用，声明需要的宿主能力 |

### id 命名规则（重要）

```
com.<作者>.<类型>.<插件名>
    └─┬─┘ └┬─┘ └──┬──┘
      │    │      └─ 插件叫啥，如 weather / rainbow / todo
      │    └─ 必须和 manifest 的 type 一致
      └─ 你的 GitHub 用户名或笔名，全小写
```

| 例子 | 说明 |
|---|---|
| ✅ `com.zzt.widget.weather` | 作者 zzt，widget 类型，叫 weather |
| ✅ `com.zzt.bubble.rainbow` | 作者 zzt，气泡样式，叫 rainbow |
| ❌ `com.foolchat.xxx` | **官方命名空间，第三方禁止占用** |
| ❌ `com.example.weather` | `example` 不是真实作者 |
| ❌ `weather` | 缺少作者和类型 |

**目录名必须等于 id**，即 `plugins/com.zzt.widget.weather/`
（`plugins/` 指 FoolChat 安装目录下的插件文件夹）。

---

## 四、四种最常见的插件，完整例子

### 例 1：主题插件（最简单）

```
com.zzt.theme.ocean/
├─ manifest.json
└─ theme.json
```

`manifest.json`：
```json
{
  "id": "com.zzt.theme.ocean",
  "name": "海洋蓝",
  "version": "1.0.0",
  "author": "zzt",
  "description": "深蓝冷色调",
  "type": "theme",
  "entry": "theme.json",
  "builtin": false,
  "defaultEnabled": false
}
```

`theme.json`（只需写想改的槽位）：
```json
{
  "light": {
    "WindowBase": "#F0F4FA",
    "BasicBase": "#FFFFFF",
    "BasicText": "#1A2A3A",
    "PrimaryNormal": "#1E6FB8"
  },
  "dark": {
    "WindowBase": "#0F1620",
    "BasicBase": "#1A232E",
    "BasicText": "#E4EAF2",
    "PrimaryNormal": "#4A9EE8"
  }
}
```

启用后到「设置 → 外观 → 主题样式」选择。

---

### 例 2：AI 工具插件（让 AI 帮你干活）

```
com.zzt.lua-tool.todo/
├─ manifest.json
└─ main.lua
```

`manifest.json`：
```json
{
  "id": "com.zzt.lua-tool.todo",
  "name": "待办提醒",
  "version": "1.0.0",
  "author": "zzt",
  "description": "让 AI 能弹提示条提醒你",
  "type": "lua-tool",
  "entry": "main.lua",
  "permissions": ["toast", "friends"],
  "builtin": false,
  "defaultEnabled": false
}
```

`main.lua`：
```lua
plugin = {
    name = "todo_remind",     -- AI 调用时的工具名，全局唯一
    description = "弹出提醒提示条。用户说「提醒我xxx」时调用",
    parameters = {
        type = "object",
        properties = {
            text = { type = "string", description = "提醒内容" }
        },
        required = { "text" }
    }
}

function invoke(argsJson)
    -- 沙箱没有 JSON 库，简单正则抠字段
    local text = string.match(argsJson or "", '"text"%s*:%s*"([^"]*)"') or ""
    if text == "" then
        return '{"status":"error","reason":"text is empty"}'
    end
    app.toast("提醒：" .. text)
    return '{"status":"ok"}'
end
```

启用后对 AI 说「提醒我下午开会」，它就会调你的工具。

**想让回复变成一块小界面**（比如时间显示成时钟卡），在返回体里加 `ui`：

```lua
return '{"status":"ok","data":{"value":"14:30"},' ..
       '"ui":{"kind":"clock","data":{"title":"本地时间","time":"14:30","seconds":":05"}}}'
```

| kind | 显示成 | 必填 data |
|---|---|---|
| `clock` | 大号时间 + 表盘 + 日期 | `time` |
| `contacts` | 在线人数 + 头像堆 | `online` `total` `friends[]` |
| `notices` | 通知列表 | `notices[]` |

不带 `ui` 时照旧是文字回复。字段全表见 `plugin-api-reference.md` 的 5.2.1。

**能用的 `app.*` 能力**（需在 `permissions` 声明）：

| API | 权限 | 做什么 |
|---|---|---|
| `app.getFriends()` | `friends` | 读好友列表（uid/名字/在线状态） |
| `app.getCurrentChat()` | `chat` | 读当前打开的会话 + 最近 50 条消息 |
| `app.sendMessage(uid, text)` | `send` | 给好友发文本（每分钟 20 条上限） |
| `app.queryDb(sql)` | `db` | 只读查本地库（songs/messages/friends） |
| `app.httpGet(url)` | `http` | 发 HTTP GET 请求 |
| `app.toast(msg)` | `toast` | 右上角提示条 |
| `app.now()` / `app.log()` | 无需 | 取时间 / 写日志 |

---

### 例 3：界面插件（自己画页面）

```
com.zzt.widget.todo/
├─ manifest.json
├─ icon.png
└─ page.qml
```

`manifest.json`：
```json
{
  "id": "com.zzt.widget.todo",
  "name": "待办清单",
  "version": "1.0.0",
  "author": "zzt",
  "description": "简单的待办事项管理",
  "type": "widget",
  "entry": "page.qml",
  "mount": "nav-page",
  "navTitle": "待办",
  "navIcon": "List",
  "icon": "icon.png",
  "builtin": false,
  "defaultEnabled": false
}
```

> **`navIcon` 用 Ela 的图标枚举名，3281 个全部可用**：
> `Cloud` `Star` `Bell` `Clock` `Camera` `Map` `Coffee` `Bookmark`
> `Calendar` `NoteSticky` `Gamepad` `Heart` `Terminal` ...
>
> - 大小写不敏感（`cloud` 也行）
> - 写不存在的名字会退回 `Globe`，日志里有警告
> - 完整清单见 `D:\study\code\ElaWidgetTools\ElaWidgetTools\ElaDef.h` 的 `enum IconName`
>
> 常用对照表见 `plugin-api-reference.md` 的 9.5 节。

`page.qml`（最小骨架，复制改内容即可）：
```qml
import QtQuick 2.15
import QtQuick.Layouts 1.15

Item {
    id: root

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

            // 标题左上角
            ColumnLayout {
                spacing: 2
                Text {
                    text: "待办清单"
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    color: bridge.textColor
                }
                Text {
                    text: "管理你的事项"
                    font.pixelSize: 12
                    color: bridge.textSecondary
                }
            }

            // 内容卡片
            Rectangle {
                Layout.fillWidth: true
                radius: 16
                color: bridge.dark ? Qt.rgba(0.10, 0.10, 0.11, 0.75)
                                   : Qt.rgba(1, 1, 1, 0.85)
                border.color: bridge.borderColor
                border.width: 1
                implicitHeight: inner.implicitHeight + 40

                ColumnLayout {
                    id: inner
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 14

                    Text {
                        text: "今天要做的事"
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: bridge.textColor
                    }
                    Text {
                        text: "还没有待办，点击下方按钮添加"
                        font.pixelSize: 13
                        color: bridge.textSecondary
                    }
                }
            }
        }
    }
}
```

**QML 里能用的 `bridge.*`**：

| 属性 | 类型 | 说明 |
|---|---|---|
| `bridge.dark` | bool | 是否深色主题 |
| `bridge.textColor` | color | 主文字色 |
| `bridge.textSecondary` | color | 次级文字色 |
| `bridge.primary` | color | 主色调 |
| `bridge.borderColor` | color | 边框色 |
| `bridge.surfaceRaised` | color | 卡片底色 |
| `bridge.userName` | string | 当前登录用户名 |
| `bridge.toast(text)` | 方法 | 弹提示条 |
| `bridge.log(text)` | 方法 | 写日志 |
| `bridge.httpGetAsync(url)` | 方法 | 异步 HTTP GET（结果走 `httpFinished`） |
| `bridge.getFriends()` | 方法 | 好友列表 JSON，需 `friends` 权限 |
| `bridge.getCurrentChat()` | 方法 | 当前会话 JSON，需 `chat` 权限 |
| `bridge.sendMessage(uid, text)` | 方法 | 发消息，需 `send` 权限 |
| `bridge.queryDb(sql)` | 方法 | 只读查库 JSON，需 `db` 权限 |
| `bridge.saveData(key, value)` | 方法 | 本地持久化，存插件目录的 `data.json` |
| `bridge.loadData(key)` | 方法 | 读本地数据，不存在返回 `undefined` |
| `bridge.clearData()` | 方法 | 清空本插件所有数据 |

**界面规范（必须遵守，否则视觉突兀）**：
- 标题 20px 加粗、左上角，副标题 12px 灰色
- 内容宽度 `Math.min(parent.width - 96, 720)` 居中
- 卡片圆角 16，内边距 20，半透明背板
- **不要用原生 `Button` / `ComboBox` / `TextField`**，必须自绘

---

### 例 3.5：带数据的界面插件（待办清单）

上面的例子只画静态界面。**要做真正有用的插件，还需要数据**——读好友、查本地库、
或者把用户输入存下来。这三件事都能通过 `bridge` 做。

```
com.zzt.widget.todo/
├─ manifest.json
└─ page.qml
```

`manifest.json`（注意 `permissions`）：
```json
{
  "id": "com.zzt.widget.todo",
  "name": "待办清单",
  "version": "1.0.0",
  "author": "zzt",
  "description": "本地待办事项管理",
  "type": "widget",
  "entry": "page.qml",
  "mount": "nav-page",
  "navTitle": "待办",
  "navIcon": "List",
  "permissions": ["toast"],
  "builtin": false,
  "defaultEnabled": false
}
```

`page.qml`：
```qml
import QtQuick 2.15
import QtQuick.Layouts 1.15

Item {
    id: root

    property var todos: []

    // 启动时读本地数据
    Component.onCompleted: {
        var saved = bridge.loadData("todos")
        if (saved !== undefined) {
            root.todos = saved
        }
    }

    function persist() {
        bridge.saveData("todos", root.todos)
    }

    function addTodo(text) {
        var list = root.todos.slice()
        list.push({ text: text, done: false })
        root.todos = list
        persist()
    }

    function toggleTodo(index) {
        var list = root.todos.slice()
        list[index].done = !list[index].done
        root.todos = list
        persist()
    }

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

            ColumnLayout {
                spacing: 2
                Text {
                    text: "待办清单"
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    color: bridge.textColor
                }
                Text {
                    text: root.todos.length > 0
                          ? (root.todos.length + " 项") : "还没有待办"
                    font.pixelSize: 12
                    color: bridge.textSecondary
                }
            }

            // 添加输入（自绘，不用原生 TextField）
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 38
                    radius: 8
                    color: bridge.dark ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(0, 0, 0, 0.04)
                    border.color: input.activeFocus ? bridge.primary : bridge.borderColor
                    border.width: 1

                    TextInput {
                        id: input
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: TextInput.AlignVCenter
                        font.pixelSize: 13
                        color: bridge.textColor
                        selectionColor: bridge.primary
                        onAccepted: {
                            if (text.trim().length > 0) {
                                root.addTodo(text.trim())
                                text = ""
                            }
                        }
                    }

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        verticalAlignment: Text.AlignVCenter
                        visible: input.text.length === 0
                        text: "添加一条待办，回车确认"
                        font.pixelSize: 13
                        color: bridge.textSecondary
                    }
                }

                Rectangle {
                    Layout.preferredWidth: 72
                    Layout.preferredHeight: 38
                    radius: 8
                    color: bridge.primary
                    Text {
                        anchors.centerIn: parent
                        text: "添加"
                        font.pixelSize: 13
                        color: bridge.dark ? "#1A1A1A" : "#FFFFFF"
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            if (input.text.trim().length > 0) {
                                root.addTodo(input.text.trim())
                                input.text = ""
                            }
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: root.todos

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 52
                        radius: 10
                        color: bridge.dark ? Qt.rgba(0.10, 0.10, 0.11, 0.75)
                                           : Qt.rgba(1, 1, 1, 0.85)
                        border.color: bridge.borderColor
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 12

                            Rectangle {
                                width: 20
                                height: 20
                                radius: 10
                                color: modelData.done ? bridge.primary : "transparent"
                                border.color: modelData.done ? bridge.primary : bridge.borderColor
                                border.width: 1.5

                                Text {
                                    anchors.centerIn: parent
                                    visible: modelData.done
                                    text: "✓"
                                    font.pixelSize: 12
                                    color: bridge.dark ? "#1A1A1A" : "#FFFFFF"
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    onClicked: root.toggleTodo(index)
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: modelData.text
                                font.pixelSize: 14
                                color: modelData.done ? bridge.textSecondary : bridge.textColor
                                font.strikeout: modelData.done
                            }
                        }
                    }
                }
            }
        }
    }
}
```

**这个例子演示了三件事**：

| 能力 | 代码 |
|---|---|
| 读持久化数据 | `Component.onCompleted` 里的 `bridge.loadData("todos")` |
| 写持久化数据 | `persist()` 里的 `bridge.saveData("todos", ...)` |
| 自绘输入框 | `Rectangle` + `TextInput` + 占位 `Text`（不用原生 `TextField`） |

**数据存在哪**：`plugins/com.zzt.widget.todo/data.json`

```json
{"todos":[{"text":"写文档","done":false},{"text":"测插件","done":true}]}
```

卸载插件时这个文件会一起消失。

**注意**：上面每次操作都直接 `saveData`。如果插件里有大量输入（如笔记），
要加节流，否则每个按键都重写整个 JSON 文件：

```qml
Timer {
    id: saveThrottle
    interval: 500
    onTriggered: bridge.saveData("note", noteInput.text)
}
TextInput {
    id: noteInput
    onTextChanged: saveThrottle.restart()
}
```

---

### 例 4：事件钩子插件（响应应用事件）

```
com.zzt.event-hook.logger/
├─ manifest.json
└─ main.lua
```

`manifest.json`：
```json
{
  "id": "com.zzt.event-hook.logger",
  "name": "消息日志",
  "version": "1.0.0",
  "author": "zzt",
  "description": "记录收到的消息",
  "type": "event-hook",
  "entry": "main.lua",
  "builtin": false,
  "defaultEnabled": false
}
```

`main.lua`：
```lua
-- 至少实现一个钩子，否则加载失败
function onMessageReceived(msg)
    app.log("[日志] " .. msg.name .. " 说：" .. msg.content)
end

function onFriendOnline(f)
    app.log("[日志] " .. f.name .. " 上线了")
end
```

**可用钩子**：

| 钩子 | 参数 | 何时触发 |
|---|---|---|
| `onAppStart()` | 无 | 应用启动 |
| `onMessageReceived(msg)` | `from` `name` `content` `time` | 收到消息（逐条） |
| `onMessageSent(msg)` | `to` `name` `content` `msgid` | 发出消息 |
| `onFriendOnline(f)` | `uid` `name` | 好友上线 |
| `onFriendOffline(f)` | `uid` `name` | 好友下线 |
| `onFriendAdded(f)` | `uid` `name` `nick` | 对方通过好友申请 |
| `onPageChanged(p)` | `page` | 切换页面 |
| `onThemeChanged(t)` | `mode`（`dark`/`light`） | 主题切换 |

**限制**：只读通知，**不能改消息**；单次执行 100ms，连续超时 5 次自动禁用。

---

## 五、怎么写、怎么装

### 1. 写

在任意目录建插件文件夹，**目录名 = id**：

```
D:\下载\com.zzt.widget.weather\
├─ manifest.json
├─ icon.png
└─ page.qml
```

### 2. 装

打开 FoolChat → **插件中心** → 「导入插件」→ 选中你的插件目录。

> 「导入插件」按钮只在**开发者模式**下显示。
> 开启方式：设置 → 高级 → 开发者模式。

也可以手工复制到 `<程序目录>/plugins/` 下，然后点「重新扫描」。

### 3. 启用

插件中心找到你的插件 → 点「启用」。

不同类型的生效时机：

| 类型 | 是否即时生效 |
|---|---|
| `theme` / `wallpaper` / `bubble-style` | ✅ 立即 |
| `widget` / `page-data` | ✅ 立即 |
| `shortcut` / `notify-rule` / `sticker` | ✅ 立即 |
| `lua-tool` / `message-filter` / `event-hook` | ⚠️ 部分需重启 |

---

## 六、调试

### 插件加载失败

插件中心卡片右下角显示 **「加载失败」**，鼠标悬停看具体原因。

常见原因：

| 提示 | 原因 |
|---|---|
| 缺少必填字段 id/name/type | manifest 漏字段 |
| 的 type 不支持 | type 写错或拼写不对 |
| 缺少 entry | 需要入口文件但没写 |
| 是 widget 插件但缺少 mount | widget 必须声明挂载点 |
| QML 文件不存在 | entry 路径写错 |
| 脚本语法错误：... | Lua 语法问题，带行号 |
| 工具名 X 已被占用 | 与内置工具或其他插件重名 |
| 是 widget 插件但缺少 mount | — |

### 日志

```
%APPDATA%\FoolChat\log\foolchat_YYYYMMDD.log
```

在代码里用 `app.log(...)` 或 `bridge.log(...)` 打日志，方便排查。

### 调试建议

1. 先用**最简单的版本**跑通（能加载、能显示），再逐步加功能
2. `manifest.json` 改完不需要重启，但要**重新扫描**（插件中心 → 重新扫描）
3. QML 报错会写进日志，搜 `QML 运行期错误`
4. Lua 脚本报错会写 `Lua 插件执行出错`

---

## 七、注意事项

### 必须遵守

| 项 | 说明 |
|---|---|
| `id` 格式 | `com.<作者>.<类型>.<插件名>`，不占用 `com.foolchat.*` |
| 目录名 | **必须等于 id** |
| `builtin` / `defaultEnabled` | 第三方全部写 `false` |
| 图片路径 | 相对插件目录，不写绝对路径 |
| 颜色 | QML 里走 `bridge.*`，不写死色值 |

### 性能红线

| 类型 | 限制 |
|---|---|
| `lua-tool` | 单次执行 2 秒，超时中断 |
| `event-hook` | 单次 100ms，连续超时 5 次禁用 |
| `message-filter` | 单次 2 秒 |
| `widget` | 每个插件拉起 QML 运行时，约 20-40 MB |

### 已知限制

| 项 | 说明 |
|---|---|
| `widget` 挂载点 | 4 个都已实现：`nav-page` / `chat-toolbar`(28×28) / `sidebar` / `chat-panel` |
| `widget` 首次打开 | QML 控件创建时会闪一下，Qt 固有行为 |
| `widget` 数据存储 | `saveData` 是**整个 JSON 重写**，频繁写入要自己节流 |
| `widget` 不能读写任意文件 | 只能写自己目录的 `data.json` |
| `page-data` 封面 | `cover` 字段不生效 |
| `event-hook` | 只能在主线程同步执行，不能做耗时操作 |
| `lua-tool` HTTP | 只有 GET，UA 固定，不能自定义 header |

---

## 八、快速对照表

| 想做什么 | 用哪个类型 | 难度 |
|---|---|---|
| 换个配色 | `theme` | ⭐ |
| 改气泡样子 | `bubble-style` | ⭐ |
| 提供壁纸 | `wallpaper` | ⭐ |
| **待办 / 笔记 / 番茄钟**（需要存数据） | `widget` + `saveData` | ⭐⭐⭐ |
| **好友列表 / 聊天记录页** | `widget` + `getFriends` / `getCurrentChat` | ⭐⭐⭐ |
| 天气 / 汇率 / RSS | `widget` + `httpGetAsync` | ⭐⭐⭐ |
| 给 AI 加个能力 | `lua-tool` | ⭐⭐ |
| 自动记录消息 | `event-hook` | ⭐⭐ |
| 过滤敏感词 | `message-filter` | ⭐⭐ |
| 加表情包 | `sticker` | ⭐ |
| 自定义按键 | `shortcut` | ⭐ |
| 免打扰时段 | `notify-rule` | ⭐ |
| 插件渲染列表页 | `page-data` | ⭐ |

---

## 九、参考

| 文件 | 内容 |
|---|---|
| `plugin-api-reference.md` | 完整接口参考（字段、API、格式） |
| `<安装目录>/plugins/` | 官方内置插件，可对照参考（源码在 `Chat/plugins/`） |
| `%APPDATA%/FoolChat/log/` | 运行日志 |
