---
name: foolchat-plugin-dev
description: >-
  Use when asked to create, modify, or debug a FoolChat plugin — 主题、壁纸、气泡样式、
  页面（QML）、数据页、AI 工具（Lua）、事件钩子、消息过滤、快捷键、通知规则、表情包。
  触发词：写个插件 / 做个天气插件 / 改插件 / 插件加载失败 / manifest.json /
  FoolChat 插件 / com.foolchat.* / nav-page / app.getFriends 等。
  不要用于修改 FoolChat 主程序自身的 C++ 代码。
license: 内部使用
metadata:
  author: FoolChat
  version: "1.1.0"
  category: plugin-authoring
---

## 这个 skill 做什么

指导你在 FoolChat 里**写一个能真正加载运行的插件**：确定类型、写 manifest、写入口文件、
安装启用、调试。所有接口以仓库文档为准，本 skill 负责"从零到能用"的完整流程。

## 权威文档（先读，别凭记忆）

| 文件 | 内容 |
|---|---|
| `docs/plugin-api-reference.md`（本 skill 目录下） | **接口的唯一权威来源**：manifest 字段、`app.*` API、各类型格式 |
| `docs/plugin-development-guide.md`（本 skill 目录下） | 上手指南：能做什么、完整示例、调试 |

**规则冲突时以 `plugin-api-reference.md` 为准。** 本 skill 里的代码片段可能落后于文档。

## 宿主能力现状（回答用户前先看这张表）

| 能力 | 状态 |
|---|---|
| 12 种插件类型 | ✅ 全部可用 |
| `app.*` 数据 API | ✅ 6 个（friends/chat/send/db/http/toast），另有 now/log 无需权限 |
| `bridge.*` 数据 API | ✅ 4 个（getFriends/getCurrentChat/sendMessage/queryDb），返回值与 Lua 侧一致 |
| `bridge` 本地持久化 | ✅ `saveData` / `loadData` / `removeData` / `clearData`，存插件目录的 `data.json` |
| 事件钩子 | ✅ 8 个，100ms 超时，连续超时 5 次自动禁用 |
| widget 挂载点 | ✅ 4 个全实现：`nav-page` / `chat-toolbar`(28×28) / `sidebar` / `chat-panel` |
| 导航图标 | ✅ **Ela 3281 个图标全可用**，`QMetaEnum` 按名查，大小写不敏感 |
| 网络 | ✅ 默认放行所有公网域名，只拦 localhost/内网 |
| 插件目录 | 可在 设置→数据→目录位置 自定义（`paths.ini`），默认是安装目录的 `plugins/` |
| 插件分组 | widget 插件统一进「插件」导航分组（`navGroup` 字段已失效） |

**做不到、别承诺**：

- 自定义导航分组（写死在「插件」组）
- 插件里读非当前会话的聊天记录（`getCurrentChat` 只给当前会话最近 50 条）
- 插件自定义 HTTP 请求头 / POST
- 插件往宿主加新的 `app.*` API（那是改主程序）
- 读写任意文件（`saveData` 只能写自己目录下的 `data.json`）
- 数据库写操作（`queryDb` 只读）

### 现在能做的典型插件

之前 QML 页面拿不到应用数据、也不能存东西，现在两者都有了：

| 插件 | 用到什么 |
|---|---|
| 待办清单 | `saveData` / `loadData` 存列表，`toast` 提醒 |
| 笔记 / 便签 | `saveData` 存正文，`Canvas` 或 `TextArea` 自绘 |
| 好友管理页 | `getFriends()` 列表 + `sendMessage()` 群发 |
| 聊天记录导出 | `getCurrentChat()` + `saveData` |
| 番茄钟 / 计时器 | `saveData` 记统计，`Timer` 计时 |
| 本地歌单搜索 | `queryDb("SELECT ... FROM songs")` |

**持久化的坑**：`saveData` 是**整个 JSON 文件重写**。如果用户每敲一个键就存一次，
几十 KB 的文件会反复落盘。**输入类插件要节流**（如 `Timer` 延迟 500ms 合并写入）：

```qml
Timer {
    id: saveThrottle
    interval: 500
    onTriggered: bridge.saveData("note", textArea.text)
}
TextArea {
    onTextChanged: saveThrottle.restart()   // 每次改动重置计时
}
```

## 硬性规范（不遵守会被拒绝加载或界面突兀）

### id 命名

```
com.<作者>.<类型>.<插件名>
```

| 项 | 要求 |
|---|---|
| 作者 | GitHub 用户名或笔名，**全小写** |
| 类型 | **必须与 manifest 的 `type` 完全一致** |
| `com.foolchat.*` | **官方命名空间，第三方禁止占用** |
| 字符 | 小写字母、数字、`.` 分隔；不要空格、下划线、中文 |

✅ `com.zzt.widget.weather` · `com.zzt.bubble.rainbow`
❌ `com.foolchat.widget.weather`（占官方域）· `com.example.weather`（example 不是作者）· `weather`

### 目录命名

**第三方插件的目录名必须等于 id**，且不要再套外层包装：

```
D:\下载\com.zzt.widget.weather\     ← 目录名 = id
├─ manifest.json
├─ icon.png
└─ page.qml
```

导入时选的就是这个目录本身（含 `manifest.json` 的那层）。

### manifest 必填

| 字段 | 第三方要求 |
|---|---|
| `builtin` | **必须 `false`** |
| `defaultEnabled` | **必须 `false`** |

### 输出位置

**只在 `D:\下载\<id>\` 产出插件文件。**

- ❌ 不要往程序目录的 `plugins/` 里放
- ❌ 不要改 `ui_settings.ini` 的启用状态
- ✅ 安装和启用由用户自己在插件中心操作

## 十二种插件类型速查

| 想做什么 | type | entry | 难度 |
|---|---|---|---|
| 换配色 | `theme` | `theme.json` | ⭐ |
| 改气泡 | `bubble-style` | `bubble.json` | ⭐ |
| 提供壁纸 | `wallpaper` | `source.json` | ⭐ |
| 加表情包 | `sticker` | 图片目录 | ⭐ |
| 快捷键 | `shortcut` | `shortcuts.json` | ⭐ |
| 免打扰 | `notify-rule` | `rules.json` | ⭐ |
| 渲染列表页 | `page-data` | `page.json` | ⭐ |
| **给 AI 加能力** | `lua-tool` | `main.lua` | ⭐⭐ |
| **响应事件** | `event-hook` | `main.lua` | ⭐⭐ |
| 过滤消息 | `message-filter` | `main.lua` | ⭐⭐ |
| **自绘完整页面** | `widget` | `page.qml` | ⭐⭐⭐ |
| 控制内置页显隐 | `page` | 无 | ⭐ |

## 开工前必问

**不确定用户要哪种插件时，先问清楚**：

1. 要做什么功能？（决定 type）
2. 需要读好友/聊天数据吗？（决定 `permissions`）
3. 需要网络请求吗？（`http` 权限）
4. 界面是完整页面，还是一行提示就够？

**不要默认选最复杂的类型。** 能弹个 toast 解决的，不要写 widget。

## 各类型的最小可用模板

### lua-tool（最常用）

`manifest.json`：
```json
{
  "id": "com.zzt.lua-tool.xxx",
  "name": "插件名",
  "version": "1.0.0",
  "author": "zzt",
  "description": "一句话说明",
  "type": "lua-tool",
  "entry": "main.lua",
  "permissions": ["toast"],
  "builtin": false,
  "defaultEnabled": false
}
```

`main.lua`：
```lua
plugin = {
    name = "my_tool",                    -- AI 调用名，全局唯一
    description = "做什么，AI 据此决定何时调用",
    parameters = {
        type = "object",
        properties = { text = { type = "string", description = "参数说明" } },
        required = { "text" }
    }
}

function invoke(argsJson)
    local text = string.match(argsJson or "", '"text"%s*:%s*"([^"]*)"') or ""
    if text == "" then
        return '{"status":"error","reason":"text is empty"}'
    end
    app.toast(text)
    return '{"status":"ok"}'
end
```

**界面级回执**（可选，加上后 AI 回复显示成一块小界面而不是文字气泡）：

```lua
return '{"status":"ok","data":{"value":"14:30"},' ..
       '"ui":{"kind":"clock","data":{"title":"本地时间","time":"14:30","seconds":":05"}}}'
```

`kind` 支持 `clock`（时间/日期）、`contacts`（好友在线）、`notices`（通知列表）；
未知 kind 退回通用回执。完整字段见 `docs/plugin-api-reference.md` 的 5.2.1。

**Lua 沙箱限制**：
- 没有 `io` / `os` / `package` / `debug`
- 没有 JSON 库，用 `string.match` 抠字段
- 单次执行 **2 秒**超时

**可用 API**（需在 `permissions` 声明）：

| API | 权限 |
|---|---|
| `app.now()` / `app.log()` | 无需 |
| `app.getFriends()` | `friends` |
| `app.getCurrentChat()` | `chat` |
| `app.sendMessage(uid, text)` | `send`（每分钟 20 条） |
| `app.queryDb(sql)` | `db`（只读 + 表白名单） |
| `app.httpGet(url)` | `http`（默认放行所有公网域名） |
| `app.toast(msg)` | `toast` |

### widget（自绘页面）

`manifest.json`：
```json
{
  "id": "com.zzt.widget.xxx",
  "name": "插件名",
  "type": "widget",
  "entry": "page.qml",
  "mount": "nav-page",
  "navTitle": "导航名",
  "navIcon": "Cloud",
  "icon": "icon.png",
  "builtin": false,
  "defaultEnabled": false,
  "author": "zzt",
  "version": "1.0.0",
  "description": "一句话说明"
}
```

`page.qml` 骨架（**照着改内容**）：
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
                    text: "页面标题"
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    color: bridge.textColor
                }
                Text {
                    text: "一句话说明"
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
                    // 卡片内容
                }
            }
        }
    }
}
```

**QML 铁律**（违反视觉会很突兀）：

| 项 | 做法 |
|---|---|
| **颜色** | 全走 `bridge.*`，**禁止写死色值** |
| **根节点** | `Item`（保持透明），不要用带 `color` 的 `Rectangle` |
| **卡片** | 圆角 16、内边距 20、半透明背板 |
| **按钮/输入框/下拉** | **全部自绘**，禁止原生 `Button` / `ComboBox` / `TextField` |
| **字号** | 标题 20 `DemiBold` / 卡片标题 15 / 正文 13 / 说明 12 |
| **内容宽** | `Math.min(parent.width - 96, 720)` 居中 |

`bridge.*` 完整 API 见 `plugin-api-reference.md` 第 9.4 节。

**数据与持久化**（manifest 里声明 `permissions` 才能用数据 API）：

| 方法 | 权限 | 返回 |
|---|---|---|
| `bridge.getFriends()` | `friends` | 好友列表 JSON |
| `bridge.getCurrentChat()` | `chat` | 当前会话 + 最近 50 条 |
| `bridge.sendMessage(uid, text)` | `send` | 发送结果 JSON，每分钟 20 条 |
| `bridge.queryDb(sql)` | `db` | 查询结果 JSON，只读 |
| `bridge.saveData(key, value)` | 无需 | 存到插件目录 `data.json` |
| `bridge.loadData(key)` | 无需 | 不存在返回 `undefined` |
| `bridge.removeData(key)` / `clearData()` | 无需 | 删单键 / 全清 |

```qml
// 读好友（需 permissions 含 "friends"）
function loadFriends() {
    var raw = bridge.getFriends()          // JSON 字符串
    if (raw.length === 0) { return }       // 无权限 / 失败
    var list = JSON.parse(raw).data.friends   // [{uid,name,nick,icon,status}]
}

// 本地存储（每插件一个 data.json，存在插件目录下，卸载即清）
bridge.saveData("todos", [{text: "写文档", done: false}])
var todos = bridge.loadData("todos")       // 不存在时是 undefined
```

**`saveData` 是整个文件重写**——输入框类插件要节流（`Timer` 500ms 合并），
否则每个按键都把整个 JSON 落一次盘。

**`navIcon` 用 Ela 枚举名，3281 个全可用**，大小写不敏感。常见：`Cloud` `Star` `Bell`
`Clock` `Camera` `Map` `Coffee` `Bookmark` `Calendar` `Gamepad` `Terminal`。

### event-hook

```lua
-- 至少实现一个钩子，否则加载失败
function onAppStart() end
function onMessageReceived(msg)   -- msg.from / name / content / time
    app.log(msg.name .. ": " .. msg.content)
end
function onFriendOnline(f) end     -- f.uid / name
function onPageChanged(p) end      -- p.page
function onThemeChanged(t) end     -- t.mode = dark|light
```

**只读，不能改消息**；单次 100ms，连续超时 5 次自动禁用。

## 调试流程

1. **写**：在 `D:\下载\<id>\` 建目录和文件
2. **装**：FoolChat → 插件中心 → 导入插件（需开发者模式：设置 → 高级）
3. **启用**：插件中心点「启用」
4. **看**：卡片右下角显示 → 已启用 / **加载失败**
   - 加载失败时**鼠标悬停卡片看原因**
5. **查日志**：`%APPDATA%\FoolChat\log\foolchat_YYYYMMDD.log`

日志关键词：
```
Lua 插件加载失败：<id> → <原因>
Lua 插件执行出错：<原因>
事件钩子执行出错：<id> / <钩子> → <原因>
QML 运行期错误：<路径>
插件图标名无法识别，已退回 Globe：<名字>
```

## 常见失败原因对照

| 提示 | 修法 |
|---|---|
| 缺少必填字段 id/name/type | 检查 manifest 三字段 |
| 的 type 不支持 | type 拼写错，对照十二种 |
| 缺少 entry | 需要入口文件的类型没写 entry |
| 是 widget 插件但缺少 mount | widget 必须声明 mount |
| QML 文件不存在 | entry 路径错 |
| 脚本语法错误：xxx | Lua 语法问题，按行号改 |
| 工具名 X 已被占用 | 与内置工具或其他插件重名，改名 |
| 无法打开脚本 | entry 路径错或文件不存在 |

## 完工自检

- [ ] `id` 是 `com.<作者>.<类型>.<插件名>`，没占 `com.foolchat.*`
- [ ] 目录名 == id，外面没套包装文件夹
- [ ] `builtin: false`、`defaultEnabled: false`
- [ ] `entry` 指向真实文件
- [ ] 用到的 `app.*` 都在 `permissions` 里
- [ ] 用到的 `bridge.getFriends` / `getCurrentChat` / `sendMessage` / `queryDb`
      都在 `permissions` 里声明（否则返回空字符串）
- [ ] 频繁写数据的地方加了节流（`saveData` 是整个 JSON 重写）
- [ ] QML 颜色全走 `bridge.*`
- [ ] QML 没有原生 `Button` / `ComboBox` / `TextField`
- [ ] 图片路径相对插件目录
- [ ] 文件只在 `D:\下载\` 下，没往 `plugins/` 里写

## 边界情况

| 情况 | 处理 |
|---|---|
| 用户要的功能做不了 | 直接说，并给最接近的替代（如用 `toast` 代替自定义通知） |
| 需要新图标 | 先查 `ElaDef.h` 的 `enum IconName`，找不到就用 `Globe`，不要发明名字 |
| 需要新 API | 那是改主程序，不属插件范围，明确告知 |
| widget 挂载点选哪个 | 4 个都已实现：`nav-page`（完整页）/ `chat-toolbar`（28×28 按钮位）/ `sidebar`（页脚导航项）/ `chat-panel`（右侧抽屉，最小宽 160） |
| 用户想要 navGroup 自定义分组 | 已失效——所有 widget 插件统一归到「插件」分组 |
| 用户要读聊天记录 | 先确认 `getCurrentChat` 只给当前会话最近 50 条 |

## 参考实现

**程序安装目录下的 `plugins/`** 有官方内置插件，类型齐全，可直接对照：

```
themes/forest-green/      主题
bubbles/glass/            气泡样式
wallpapers/alcy/          壁纸源
tools/datetime/           Lua AI 工具
filters/autoreply/        Lua 消息过滤
pages/github-trending/    数据页（page-data）
pages/blog/               页面开关（page）
shortcuts/quick/          快捷键
notifyrules/quiet/        通知规则
stickers/heads/           表情包
widgets/clock/            QML 界面（widget）
```

> `event-hook` 目前没有内置示例，模板见上文。
