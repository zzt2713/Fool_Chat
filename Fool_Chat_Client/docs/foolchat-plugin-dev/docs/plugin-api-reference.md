# FoolChat 插件开发接口参考

> 面向第三方/自动化插件开发者（含 AI 生成插件）。
> **本文件是插件能力的唯一权威来源。宿主每开放一个新接口，必须同步更新本文件。**
>
> 最后更新：2026-12-05

---

## 0. 开发规范（必读）

这一节是硬性约定，不符合规范的插件会被拒绝加载或在界面上显得突兀。

### 0.1 插件 ID 命名

**统一格式：`com.<作者>.<类型>.<插件名>`**

| 来源 | 格式 | 例子 |
|---|---|---|
| **内置**（官方） | `com.foolchat.<类型>.<插件名>` | `com.foolchat.bubble.rainbow`<br>`com.foolchat.widget.clock` |
| **第三方** | `com.<作者>.<类型>.<插件名>` | `com.zzt.widget.weather`<br>`com.zzt.bubble.rainbow` |

**`<类型>` 必须与 manifest 的 `type` 一致**（`theme` / `wallpaper` / `page` / `page-data` /
`bubble-style` / `lua-tool` / `message-filter` / `event-hook` / `widget` / `shortcut` /
`notify-rule` / `sticker`）。

规则：

- **`com.foolchat.*` 是官方命名空间，第三方禁止占用**
- id 全局唯一，撞 id 的后一个会被静默跳过（`PluginMgr::scan()` 去重）
- id 同时是**启用状态的持久化键**，改了 id 等于换插件，用户要重新启用
- 全小写，段之间用 `.` 分隔，不要空格、下划线和中文

### 0.2 目录命名

| 来源 | 目录名 | 位置 |
|---|---|---|
| **第三方** | **必须等于 manifest 的 `id`** | 用户通过「导入插件」自行安装 |
| **内置** | 简短英文（`clock` / `weather`），按类型分子目录 | `Chat/plugins/<类型>/<名字>/`，随程序发布 |

```
D:\下载\com.zzt.widget.weather\   ← 第三方：目录名 = id
├─ manifest.json
└─ page.qml
```

**不要在插件目录外再套一层包装文件夹。** 「导入插件」选的是含 `manifest.json` 的那个目录本身。

**内置插件例外**：目录按类型分组（`plugins/widgets/clock/`），目录名不用 id——
它们随程序发布，不需要和第三方区分。

### 0.3 默认启用状态

| 类型 | `defaultEnabled` |
|---|---|
| `theme` / `wallpaper` | `true`（用户需要它们立即可见） |
| **其余全部** | **`false`**（用户主动启用才加载） |

`widget` 插件尤其重要：它会拉起 QML 运行时（约 20-40 MB），默认关闭能省下这笔开销。

### 0.4 QML 界面视觉规范

第三方 widget 插件的界面必须和内置页保持一致，否则观感割裂。

#### 布局骨架：标题左上角，内容自由扩展

**页面第一屏永远是「标题 + 副标题」，左上角对齐；标题下面是内容区，可自由布局。**

```qml
Item {
    id: root

    Flickable {                              // 内容超出时竖直滚动
        anchors.fill: parent
        contentWidth: width
        contentHeight: col.implicitHeight + 64
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: col
            width: Math.min(parent.width - 96, 720)   // 最大宽 720，居中
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.topMargin: 32
            spacing: 16

            // ---- 页头：标题左上角 ----
            RowLayout {
                Layout.fillWidth: true

                ColumnLayout {
                    spacing: 2
                    Text {
                        text: "天气"                    // 页面标题
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        color: bridge.textColor
                    }
                    Text {
                        text: "查看当前天气与未来走势"   // 副标题
                        font.pixelSize: 12
                        color: bridge.textSecondary
                    }
                }

                Item { Layout.fillWidth: true }

                // 右侧放该页的全局操作（刷新等）
                // ...
            }

            // ---- 内容区：从这里开始自由布局 ----
            // 卡片、列表、图表都可以，按下面的卡片规范
        }
    }
}
```

**要点：**

| 项 | 值 / 做法 |
|---|---|
| 容器 | 外层 `Flickable`，内层 `ColumnLayout` |
| 内容宽度 | `Math.min(parent.width - 96, 720)`，水平居中 |
| 上边距 | 32 px |
| 标题 | 20 px，`Font.DemiBold`，左对齐 |
| 副标题 | 12 px，`textSecondary`，紧贴标题下方（间距 2） |
| 标题右侧 | 放全局操作按钮（刷新、切换等） |
| 内容区 | **标题之下自由发挥**，多块内容之间 16 px |

#### 卡片

内容块用半透明圆角卡片承载，不直接贴壁纸。

```qml
Rectangle {
    Layout.fillWidth: true
    radius: 16
    color: bridge.dark ? Qt.rgba(0.10, 0.10, 0.11, 0.75)
                       : Qt.rgba(1, 1, 1, 0.85)
    border.color: bridge.borderColor
    border.width: 1
    implicitHeight: inner.implicitHeight + 40     // 内边距 20

    ColumnLayout {
        id: inner
        anchors.fill: parent
        anchors.margins: 20
        spacing: 14
        // 卡片内容
    }
}
```

壁纸明暗不可控，**不套卡片的文字在浅色壁纸下会看不清**。

#### 颜色

**一律走 `bridge.*`，禁止写死色值。**

| 用途 | 取值 |
|---|---|
| 主文字 | `bridge.textColor` |
| 次级文字 | `bridge.textSecondary` |
| 强调/链接 | `bridge.primary` |
| 卡片底（主色块） | `bridge.dark ? rgba(0.10,0.10,0.11,0.75) : rgba(1,1,1,0.85)` |
| 次级色块 | `bridge.dark ? rgba(1,1,1,0.06) : rgba(0,0,0,0.04)` |
| 边框 | `bridge.borderColor` |
| 页面底 | `bridge.pageBackground` |

**注意：** `bridge.dark ? ... : ...` 这类表达式只在 `dark` 变化时重算。颜色函数值变化不会触发刷新，
需要随主题联动的自绘内容（如 `Canvas`）要在 `bridge.themeChanged` 里调 `requestPaint()`。

#### 字号与间距

| 项 | 值 |
|---|---|
| 页面标题 | 20 px，`Font.DemiBold` |
| 副标题 / 元信息 | 12 px |
| 卡片小标题 | 15 px，`Font.DemiBold` |
| 正文 / 标签 | 13 px |
| 数值 / 强调 | 15 px |
| 大号数值（温度、时间） | 72–88 px，`Font.Light` |
| 卡片内边距 | 20–24 px |
| 卡片圆角 | 16 px |
| 内容块间距 | 16 px |
| 信息行间距 | 12–14 px |

#### 按钮

**自绘，不用原生 `Button`**——原生控件的描边、圆角、配色和应用风格不统一。

```qml
Rectangle {
    Layout.preferredWidth: 84
    Layout.preferredHeight: 34
    radius: 8
    color: enabled ? bridge.primary
                   : (bridge.dark ? Qt.rgba(1,1,1,0.05) : Qt.rgba(0,0,0,0.03))

    Text {
        anchors.centerIn: parent
        text: "刷新"
        font.pixelSize: 13
        color: enabled ? (bridge.dark ? "#1A1A1A" : "#FFFFFF") : bridge.textSecondary
    }

    MouseArea {
        anchors.fill: parent
        onClicked: { /* ... */ }
    }
}
```

**同样不要用原生 `ComboBox` / `TextField`**，需要输入或下拉时自绘：

- 输入框：`Rectangle` + `TextInput`，边框 `bridge.borderColor`，聚焦时 `bridge.primary`
- 下拉：`Rectangle` + `MouseArea` 切换展开态 + 自绘选项列表

#### 状态

任何异步操作都要有四种状态。

| 状态 | 表现 |
|---|---|
| 空 | 提示「点刷新获取数据」之类的引导 |
| 加载中 | 显示「加载中…」，禁用触发按钮 |
| 错误 | 红色文字给出原因，不要只显示空白 |
| 有数据 | 正常内容 |

### 0.5 图片资源规范

不同插件类型用到图片的地方不同，规则各异。**所有图片路径都相对插件目录，不要写绝对路径。**

#### 0.5.1 插件卡片图标（`icon` 字段，所有类型通用）

```json
{
  "icon": "icon.png"
}
```

| 项 | 规则 |
|---|---|
| 位置 | 插件根目录下，路径写在 `icon` 字段（相对路径） |
| 格式 | `png` / `jpg` / `jpeg` / `bmp` / `webp` / `svg`（Qt 支持即可） |
| 尺寸 | **推荐 96×96 到 256×256**，方形最佳 |
| 缩放 | 宿主统一缩放到 96×96，`KeepAspectRatio` + 平滑插值 |
| 缺失时 | 读不到文件则退回**按 id 哈希生成的彩色占位图**（带类型图标） |

**建议：**

- 用**透明背景 PNG**，卡片在不同主题下都不突兀
- 非方形图也能用，但会按比例留白，不如方形协调
- 深色浅色主题通用一张即可

#### 0.5.2 表情包图片（`sticker` 类型）

```json
{
  "type": "sticker",
  "entry": "images"
}
```

| 项 | 规则 |
|---|---|
| 目录 | `entry` 指向的目录，默认 `images/`（entry 为空时） |
| 格式 | **只认 `png` / `jpg` / `jpeg` / `gif` / `webp`** |
| 排序 | 按文件名 `QDir::Name` 升序，**建议加数字前缀**（`01-happy.png`） |
| 子目录 | **不递归**，只扫一层 |
| 空目录 | 目录不存在或没有可用图片 → 整个插件不加载 |

**命名规则很重要**：消息里用 `[sticker:插件id/文件名]` 标记，文件名就是标记的一部分。

```
plugins/stickers/my-pack/
├─ manifest.json          id: com.zzt.sticker.my-pack
└─ images/
   ├─ 01-happy.png   →   [sticker:com.zzt.sticker.my-pack/01-happy.png]
   ├─ 02-sad.png
   └─ 03-love.png
```

**双方都装了同一表情包**才渲染成图片，否则显示标记原文。

#### 0.5.3 气泡背景图（`bubble-style` 类型）

```json
{
  "light": {
    "self": {
      "backgroundImage": "bg.png"
    }
  }
}
```

| 项 | 规则 |
|---|---|
| 位置 | 相对**插件目录**的路径（不是 `bubble.json` 所在位置） |
| 格式 | `png` / `jpg` / `jpeg` / `bmp` / `webp` |
| 优先级 | `backgroundImage` **优先于** `background` 色值 |
| 拉伸 | **整体拉伸填满气泡**，无 9-slice，长宽比例不同会变形 |

**设计建议：**

- 做成**可拉伸的纹理**（纯色 + 轻微噪点 / 渐变），避免有具体形状的图
- 尺寸取常见气泡大小（约 200×80）即可，太大的图没必要
- 明暗主题各准备一张更好，写在不同分支里

#### 0.5.4 壁纸源图片（`wallpaper` 类型）

```json
{
  "items": [
    { "id": "my.photo", "name": "我的壁纸", "group": "壁纸", "url": "https://example.com/random.jpg" }
  ]
}
```

| 项 | 规则 |
|---|---|
| `url` | **必须返回可直接显示的图片**（HTTP 响应体是图片字节，不是 HTML 页面） |
| 格式 | `png` / `jpg` / `jpeg` / `bmp` / `webp`，跟随 Content-Type |
| 位置 | 远程 URL，不支持本地文件 |
| 缓存 | 宿主下载后存到 `%APPDATA%/FoolChat/wallpaper/` |
| 失败 | 下载失败或解码失败 → 该项不可用，不影响其他项 |

**推荐用「每次请求返回随机图」的接口**，这样点「换一张」才有变化。

#### 0.5.5 数据页封面（`page-data` 类型，当前不生效）

```json
{ "fields": { "cover": "owner.avatar_url" } }
```

> **当前版本 `cover` 字段不生效**：`GenericListPage` 未实现封面下载。写了也不会报错，但不会显示。

### 0.6 网络访问

**默认放行所有公网域名，插件无需改配置就能调任意 HTTP API。**

- 本机与内网地址**始终拒绝**：`localhost`、`127.x`、`10.x`、`192.168.x`、`172.16-31.x`
- 需要收紧权限时，在**程序目录的 `config.ini`** 的 `[plugin.http]` 填 `allowed_domains`（逗号分隔），
  填了就变成白名单模式，只有列出的域名及其子域可访问
- 请求 UA 由宿主统一设置（默认 `curl/8.0`），**插件无法自定义请求头**
- 只有 GET，没有 POST / 自定义 header / 请求体

> wttr.in 这类服务对浏览器 UA 返回 HTML，对 `curl/*` 才返回 JSON —— 宿主已经处理好了。

### 0.7 加载失败怎么看

插件中心卡片右下角会显示：

| 角标 | 含义 |
|---|---|
| 未启用 | 用户没启用 |
| 已启用 | 正常加载 |
| **加载失败** | 鼠标悬停看完整原因（语法错误、缺字段、工具名冲突等） |
| 待重启 | 已启用但需要重启才生效 |

日志位置：`%APPDATA%/FoolChat/log/foolchat_YYYYMMDD.log`

---

## 1. 快速开始

一个最小可用的 AI 工具插件：

```
<你的插件目录，目录名 = id>/
├─ manifest.json
└─ main.lua
```

`manifest.json`：

```json
{
  "id": "com.yourname.lua-tool.my-tool",
  "name": "我的工具",
  "version": "1.0.0",
  "author": "你的名字",
  "description": "这个工具做什么",
  "type": "lua-tool",
  "entry": "main.lua",
  "minAppVersion": "1.0.0",
  "builtin": false,
  "defaultEnabled": false,
  "permissions": ["friends", "toast"]
}
```

`main.lua`：

```lua
plugin = {
    name = "my_tool",              -- AI 调用时的工具名，全局唯一
    description = "工具做什么，AI 据此决定何时调用",
    parameters = {
        type = "object",
        properties = {
            text = { type = "string", description = "参数说明" }
        },
        required = { "text" }
    }
}

function invoke(argsJson)
    local text = string.match(argsJson or "", '"text"%s*:%s*"([^"]*)"') or ""
    app.toast("收到：" .. text)
    return '{"status":"ok","data":{"value":"' .. text .. '"}}'
end
```

放到 **`<FoolChat 安装目录>/plugins/<你的插件 id>/`** → 插件中心点「重新扫描」→ 启用。

> 「导入插件」按钮是更省事的方式（开发者模式下可见）：直接选你的插件目录，
> 宿主会自动复制到 `plugins/` 下。路径不确定时，用「设置 → 数据 → 插件目录」的
> 「打开」按钮可以直接跳到那个文件夹。

---

## 2. manifest.json 字段

所有插件类型共用同一份 manifest。

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `id` | string | ✅ | 全局唯一，格式 `com.<作者>.<类型>.<插件名>`。**同时是启用状态的持久化键，改 id 等于换插件** |
| `name` | string | ✅ | 插件中心显示名 |
| `type` | string | ✅ | 见第 3 节，决定用哪个加载器 |
| `version` | string | — | 语义化版本（`1.0.0`），仅展示 |
| `author` | string | — | **作者名**，插件中心显示；`builtin:true` 时显示「官方」 |
| `description` | string | — | 一句话描述，卡片显示 |
| **`homepage`** | string | — | **作者主页或代码仓库链接**（可选），鼠标悬停卡片显示，便于用户溯源 |
| `entry` | string | 视类型 | 入口文件相对路径。`theme` 可省，`page` 不需要 |
| `icon` | string | — | 卡片图标相对路径，**推荐 96×96 方形 PNG**；为空/读不到时按 id 哈希生成彩色占位图，详见 0.5.1 |
| `minAppVersion` | string | — | 宿主最低版本（`1.0.0`），低于时拒绝加载 |
| `builtin` | bool | — | 内置插件，卡片标「内置」。**第三方必须写 `false`** |
| `defaultEnabled` | bool | — | 无用户配置时的初始启用状态，**第三方必须写 `false`** |
| `permissions` | string[] | — | **仅 lua-tool 有效**，见第 5 节 |

### widget 专属字段（仅 `type: "widget"`）

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `mount` | string | ✅ | 挂载点：`nav-page` / `chat-toolbar` / `sidebar` / `chat-panel`，见第 9 节 |
| `navTitle` | string | — | 导航项标题，缺省取 `name`（`mount=nav-page` 时用） |
| `navIcon` | string | — | 导航项图标名，见 9.5 |
| `navGroup` | string | — | **已失效**，所有插件页统一归到「插件」分组 |

### 运行期状态（只读，不要写进 manifest）

| 字段 | 说明 |
|---|---|
| `loadError` | 最近一次加载失败原因，非空时卡片显示「加载失败」 |
| `pendingRestart` | 已启用但需重启生效，卡片显示「待重启」 |

---

## 3. 十二种插件类型

| type | 执行代码 | 入口 | 能力 |
|---|---|---|---|
| `theme` | 否 | `theme.json`（可省） | 覆盖 43 个 Ela 主题色槽位 |
| `wallpaper` | 否 | `source.json` | 提供一组随机图片接口 |
| `page` | 否 | 无 | 控制**内置页面**导航项显隐 |
| `page-data` | 否 | `page.json` | 插件给 JSON，宿主渲染通用列表页 |
| `bubble-style` | 否 | `bubble.json` | 消息气泡视觉样式 |
| `lua-tool` | **是（Lua）** | `main.lua` | 定义 AI 可调用的工具 |
| `message-filter` | **是（Lua）** | `main.lua` | 拦截/改写收到的消息 |
| `event-hook` | **是（Lua）** | `main.lua` | 响应应用内事件（只读通知） |
| `widget` | **是（QML）** | `page.qml` | 用 QML 画界面，挂到导航栏 |
| `shortcut` | 否 | `shortcuts.json` | 声明按键 → 已有动作映射 |
| `notify-rule` | 否 | `rules.json` | 免打扰时段 + 关键词白名单 |
| `sticker` | 否 | 图片目录 | 自定义表情包 |

---

## 4. Lua 沙箱约定

所有执行 Lua 的插件类型共用同一套沙箱。

### 可用标准库

`base`（含 `print`、`type`、`pairs`、`ipairs`、`pcall` 等）、`string`、`table`、`math`、`coroutine`

### 被禁用的全局

| 名称 | 原因 |
|---|---|
| `io` | 文件读写 |
| `os` | 系统调用 |
| `package` | 模块加载 |
| `debug` | 调试钩子 |
| `dofile` / `loadfile` / `load` | 动态加载代码 |
| `collectgarbage` | 干扰宿主 GC |

**推论：插件不能读写文件、不能执行外部程序、不能加载其他模块。** 所有外部能力必须通过第 5 节的 `app.*` 申请。

### 执行限制

| 项 | 值 | 说明 |
|---|---|---|
| 单次执行超时 | **2000 ms** | 指令计数钩子每 1000 条检查一次，超时抛 `script timeout` 并中断 |
| 阻塞 API 豁免 | `app.httpGet` 返回后顺延 2000 ms | 网络等待不计入脚本预算 |
| 插件间隔离 | 每个插件独占一个 `lua_State` | 全局变量互不可见 |

**插件在主线程同步执行，禁止写死循环或长时间计算。**

---

## 5. 宿主 API（`app` 表）

> **只有 `lua-tool` 插件注入 `app` 表。**
> `message-filter` 插件**不注入任何 `app.*`**，脚本里调用会得到 `attempt to call a nil value`。

### 4.1 权限模型

`manifest.json` 的 `permissions` 数组声明所需能力。**未声明的 API 调用返回错误，不会静默失败。**

| 权限名 | 对应 API | 卡片显示 |
|---|---|---|
| `friends` | `app.getFriends()` | 好友列表 |
| `chat` | `app.getCurrentChat()` | 聊天内容 |
| `send` | `app.sendMessage()` | 发送消息 |
| `db` | `app.queryDb()` | 本地数据库 |
| `http` | `app.httpGet()` | 网络访问 |
| `toast` | `app.toast()` | 提示条 |

未知权限名会被忽略并记日志，不影响插件加载。

**权限只是声明，不是安全隔离**——插件可信，用户可在插件中心看到权限列表。

### 4.2 `app.now()`

```lua
local s = app.now()   -- "2026-12-05 14:30:05"
```

返回本地时间字符串，格式固定 `yyyy-MM-dd HH:mm:ss`。无需权限。

### 4.3 `app.log(msg)`

```lua
app.log("调试信息")
```

写入宿主日志 `%APPDATA%/FoolChat/log/foolchat_YYYYMMDD.log`，前缀 `[lua]`。无需权限。

### 4.4 `app.getFriends()` — 权限 `friends`

```lua
local json = app.getFriends()
```

返回 JSON 字符串：

```json
{
  "status": "ok",
  "data": {
    "total": 2,
    "friends": [
      {
        "uid": 10001,
        "name": "zhangsan",
        "nick": "张三",
        "icon": "http://.../avatar.png",
        "status": 1
      }
    ]
  }
}
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `uid` | int | 好友 uid，可用于 `sendMessage` |
| `name` | string | 账号名 |
| `nick` | string | 昵称 |
| `icon` | string | 头像 URL/路径 |
| `status` | int | `0` 离线 / `1` 在线 |

**不返回**备注（`back`）与个性签名（`desc`）——隐私保护，内置工具另有通道。

### 4.5 `app.getCurrentChat()` — 权限 `chat`

```lua
local json = app.getCurrentChat()
```

返回**当前打开的会话**与最近最多 **50** 条消息：

```json
{
  "status": "ok",
  "data": {
    "uid": 10001,
    "name": "张三",
    "messages": [
      { "msgid": "...", "from": 10001, "content": "在吗", "time": 1733400000000 }
    ]
  }
}
```

| 字段 | 说明 |
|---|---|
| `uid` / `name` | 会话对象；`name` 已按「备注 > 昵称 > 账号」取显示名 |
| `messages[].msgid` | 消息 id |
| `messages[].from` | 发送者 uid |
| `messages[].content` | 文本内容 |
| `messages[].time` | 毫秒时间戳 |

**失败情形**：聊天页未就绪、没有打开任何会话、会话对象不是好友，均返回 `{"status":"error","reason":"..."}`。

### 4.6 `app.sendMessage(uid, text)` — 权限 `send`

```lua
local rsp = app.sendMessage(10001, "你好")
```

成功返回 `{"status":"ok","data":{"touid":10001}}`。

**约束：**

| 项 | 限制 |
|---|---|
| 目标 | 必须是好友，`uid > 0`；AI 助手（`-1`）不可发送 |
| 长度 | 最多 **1024** 字符 |
| 频率 | **每插件每分钟 20 条**，超限返回 `rate limited` |
| 内容 | 仅纯文本，不支持图片/文件 |

发送后消息会**同时**落到本地会话与 TCP 服务端，对方实时收到。

### 4.7 `app.queryDb(sql)` — 权限 `db`

```lua
local rsp = app.queryDb("SELECT id, title, artist FROM songs LIMIT 10")
```

返回 `{"status":"ok","data":{"rows":[{"列名":"值"}]}}`，最多 **200** 行。

**白名单规则：**

| 规则 | 说明 |
|---|---|
| 只允许 `SELECT` | 语句必须以 `select` 开头 |
| 单条语句 | 含 `;` 直接拒绝 |
| 禁写关键字 | `insert/update/delete/drop/alter/create/replace/attach/pragma/vacuum` |
| 表白名单 | 仅 `songs`、`messages`、`friends` |

数据库是本地 SQLite `%APPDATA%/FoolChat/foolchat.db`。

> 当前 `messages` / `friends` 表**只有结构、暂无数据写入**，查询结果通常为空。

### 4.8 `app.httpGet(url)` — 权限 `http`

```lua
local rsp = app.httpGet("https://api.github.com/repos/boostorg/asio")
```

返回 `{"status":"ok","data":{"body":"<响应原文>"}}`。

**约束（来自程序目录 `config.ini` 的 `[plugin.http]` 段）：**

```ini
[plugin.http]
; 留空 = 放行所有公网域名（推荐，插件作者无需改配置）
allowed_domains =
; 部分 API（如 wttr.in）对浏览器 UA 返回 HTML，必须用 curl/* 才给 JSON
user_agent = curl/8.0
timeout_ms = 8000
max_response_kb = 512
```

| 项 | 说明 |
|---|---|
| 域名白名单 | **留空 = 放行所有公网域名**；填了才启用白名单（精确或子域匹配） |
| 内网拦截 | `localhost`、`127.x`、`10.x`、`192.168.x`、`172.16-31.x` **始终拒绝** |
| 协议 | 仅 `http` / `https` |
| UA | 由宿主统一设置（`user_agent`，默认 `curl/8.0`），**插件无法自定义** |
| 超时 | `timeout_ms`，夹在 500–15000 |
| 响应上限 | `max_response_kb`，超出截断（8–4096 KB） |
| 方法 | 只有 GET，不支持 POST / 自定义 header / 请求体 |

**这是同步阻塞调用**，最长阻塞 `timeout_ms`。不要在一次工具调用里串行发起多次请求。

### 4.9 `app.toast(msg)` — 权限 `toast`

```lua
app.toast("操作完成")
```

在窗口右上角弹出提示条，3 秒后消失。返回 `{"status":"ok"}`。

---

## 6. lua-tool 插件契约

### 5.1 必需的全局表 `plugin`

```lua
plugin = {
    name = "工具名",              -- 必填，全局唯一，AI 用它标识工具
    description = "给 AI 看的说明", -- 决定 AI 何时选择这个工具
    parameters = {                -- JSON Schema，可省略
        type = "object",
        properties = { ... },
        required = { ... }
    }
}
```

**兼容旧写法**：`args_schema` 等价于 `parameters`。

### 5.2 必需的全局函数 `invoke(argsJson)`

```lua
function invoke(argsJson)
    return '{"status":"ok","data":{"value":"结果"}}'
end
```

- `argsJson` 是 **JSON 字符串**，不是 table，需要自己解析
- 返回值必须是**字符串**，约定为 JSON
- 返回值格式建议统一：

| 情况 | 返回 |
|---|---|
| 成功 | `{"status":"ok","data":{...}}` |
| 失败 | `{"status":"error","reason":"原因"}` |

### 5.2.1 界面级回执 `ui`

返回值里可以多带一个 `ui` 对象，声明**这次调用该在聊天区渲染成什么界面**。
带上它以后，AI 回复不再显示文字气泡，而是换成一块回执卡。

```json
{
  "status": "ok",
  "data": { "value": "14:30:05" },
  "ui": {
    "kind": "clock",
    "data": { "title": "本地时间", "tool": "query_datetime", "time": "14:30", "seconds": ":05" }
  }
}
```

| 字段 | 说明 |
|---|---|
| `ui.kind` | 卡片类型，见下表；未知 kind 退回通用回执（`ui.data.text` + `ui.data.title`） |
| `ui.data` | 该类型的字段，缺字段时按空处理，不会崩 |

**当前支持的 kind：**

| kind | 用途 | data 字段 |
|---|---|---|
| `clock` | 时间 / 日期 | `title` `tool` `time`（如 `14:30`） `seconds`（如 `:05`） `date`（如 `2026 年 12 月 5 日 · 星期五`） `hour` `minute` `second`（驱动表盘指针） `zone` `zoneLabel` `note` |
| `contacts` | 通讯录 / 在线状态 | `title` `tool` `total`（好友总数） `online`（在线数） `friends`（数组，每项 `{uid,name}`，最多展示 3 个头像） |
| `notices` | 通知公告列表 | `title` `tool` `notices`（数组，字段同通知页：`title` `content` `author` `level` `delivered`，最多展示 3 条） |
| 其他任意字符串 | 通用回执 | `title` `tool` `text`（失败时 `status` 填 `"error"`，文字转成警示色） |

**注意：**

- `ui` 只影响界面，**AI 模型看不到它**，它只看得到 `data`
- 同一次调用只能渲染一张卡：`executeToolCall` 收到多个 `ui` 时只取最后一个
- 卡片宽度 250–360 px，字号跟随 Ctrl+滚轮缩放
- 没有 `ui` 的工具照常走文字回复，两者可以混用

`clock` 示例（时间插件）：

```lua
local ui = '{"ui":{"kind":"clock","data":{"title":"本地时间","tool":"query_datetime",' ..
           '"time":"' .. hh .. ':' .. mm .. '","seconds":":' .. ss .. '",' ..
           '"date":"' .. y .. ' 年 ' .. mo .. ' 月 ' .. d .. ' 日 · ' .. week .. '",' ..
           '"hour":' .. tonumber(hh) .. ',"minute":' .. tonumber(mm) ..
           ',"second":' .. tonumber(ss) .. '}}}'
return '{"status":"ok","data":{"value":"' .. result .. '"},' .. string.sub(ui, 2) .. '}'
```

### 5.3 工具名冲突

工具名与**内置工具或其他插件**重名时，**整个插件加载失败**，卡片显示「加载失败：工具名 X 已被占用」。

内置工具名（不可占用）：

```
switch_theme  open_page  window_minimize  window_center  set_font_size
edit_remark   clear_cache  set_notify  query_contacts  query_notices
publish_dynamic
```

### 5.4 最小 JSON 解析

沙箱没有 JSON 库。常用做法：

```lua
-- 取字符串字段
local function field(json, key)
    return string.match(json or "", '"' .. key .. '"%s*:%s*"([^"]*)"')
end

-- 取整数字段
local function intField(json, key)
    return tonumber(string.match(json or "", '"' .. key .. '"%s*:%s*(%-?%d+)') or "")
end
```

回传字符串前要转义：

```lua
local function quote(s)
    s = string.gsub(s or "", "\\", "\\\\")
    s = string.gsub(s, '"', '\\"')
    s = string.gsub(s, "\n", "\\n")
    return s
end
```

---

## 7. message-filter 插件契约

```lua
function on_message(from_uid, from_name, content)
    -- 返回 nil    → 放行，保持原文
    -- 返回 字符串  → 用该字符串替换消息内容
    -- 返回 false   → 拦截，不投递给界面
    return nil
end
```

- 每条收到的消息按插件加载顺序依次调用
- **任一插件拦截或替换即停止后续询问**
- 超时 2000 ms
- **不注入 `app` 表**：脚本里没有 `app.now` / `app.log`，也没有任何数据 API

---

## 8. event-hook 插件契约

**只读通知，不能改消息。** 要改写消息请用 `message-filter`。

插件在 `main.lua` 里实现任意个钩子函数，宿主在事件发生时调用。
参数是一张 Lua table，字段见下表。

```lua
function onAppStart()
    app.log("应用已启动")
end

function onMessageReceived(msg)
    app.log("来自 " .. msg.name .. "：" .. msg.content)
end
```

### 8.1 支持的钩子

| 钩子 | 参数 | 触发时机 |
|---|---|---|
| `onAppStart()` | 无 | 聊天主窗口初始化完成 |
| `onMessageReceived(msg)` | `from` `name` `content` `time` | 收到好友消息，**逐条**触发 |
| `onMessageSent(msg)` | `to` `name` `content` `msgid`（`source` 可选） | 发出消息。用户手动发送时无 `source`；插件经 `app.sendMessage` 发送时 `source` 为 `"plugin"` |
| `onFriendOnline(f)` | `uid` `name` | 好友上线 |
| `onFriendOffline(f)` | `uid` `name` | 好友下线 |
| `onFriendAdded(f)` | `uid` `name` `nick` | 对方通过好友申请 |
| `onPageChanged(p)` | `page`（导航节点 key） | 切换页面 |
| `onThemeChanged(t)` | `mode`（`dark` / `light`） | 主题切换 |

**至少要实现一个钩子**，否则插件加载失败。

### 8.2 可用的 `app` API

event-hook 插件**只注入两个函数**，拿不到好友列表、聊天内容等数据：

| API | 说明 |
|---|---|
| `app.log(msg)` | 写宿主日志 |
| `app.now()` | 返回 `"yyyy-MM-dd HH:mm:ss"` |

### 8.3 性能保护

钩子在**主线程同步执行**，消息类事件频率高，所以限制很严：

| 项 | 值 |
|---|---|
| 单次调用超时 | **100 ms** |
| 超时处理 | 中断该插件本次调用，继续执行后续插件 |
| 自动禁用 | 同一钩子**连续超时 5 次**后停用该插件，卡片显示原因 |

**不要在钩子里做耗时操作**（网络、大量计算）。需要网络请改用 `lua-tool` 的 `app.httpGet`。

### 8.4 与 message-filter 的分工

| 插件类型 | 能改消息 | 用途 |
|---|---|---|
| `message-filter` | ✅ 可拦截/替换 | 敏感词过滤、自动回复 |
| `event-hook` | ❌ 只读 | 消息统计、日志、外部通知 |

两者可以同时启用，互不干扰。

---

## 9. widget 插件契约

用 **QML** 画界面，宿主用 `QQuickWidget` 挂到指定位置。

### 9.1 目录结构

```
plugins/widgets/my-page/
├─ manifest.json
└─ page.qml
```

### 9.2 manifest 专属字段

除公共字段外，widget 插件必须声明 `mount`：

| 字段 | 必填 | 说明 |
|---|---|---|
| `mount` | ✅ | 挂载点，见下表 |
| `navTitle` | — | 导航项标题（`mount=nav-page` 时用），缺省取 `name` |
| `navIcon` | — | 导航项图标名，见 9.5 |
| `navGroup` | — | **已失效**：所有 widget 插件统一归到「插件」分组，写了也不生效 |
| `entry` | ✅ | QML 文件相对路径 |

```json
{
  "id": "com.yourname.widget.weather",
  "name": "天气",
  "version": "1.0.0",
  "author": "你的名字",
  "description": "查看天气预报",
  "type": "widget",
  "entry": "page.qml",
  "mount": "nav-page",
  "navTitle": "天气",
  "navIcon": "Cloud",
  "builtin": false,
  "defaultEnabled": false
}
```

### 9.3 挂载点

| mount | 位置 | 尺寸约定 |
|---|---|---|
| `nav-page` | 左侧导航栏新增一项，点开是完整页面 | 自适应，铺满页面 |
| `chat-toolbar` | 聊天输入框工具条右侧（发送按钮左边） | **固定 28×28** |
| `sidebar` | 左侧导航栏底部，作为页脚导航项 | 自适应页面 |
| `chat-panel` | 聊天区右侧抽屉（可拖拽调宽） | 最小宽 160 |

**注意：**

- `chat-toolbar` 尺寸只有 28×28，只能放一个图标按钮，**不要塞复杂布局**
- `chat-panel` 默认收起在右侧，用户拖分隔条才展开
- `sidebar` 用页脚导航项实现（Ela 没暴露往导航栏塞任意控件的接口），点开后是完整页面

声明未知挂载点时，插件会被跳过并记日志，不影响其他插件。

### 9.4 QML 里可用的 `bridge` 对象

宿主注入一个名为 `bridge` 的上下文对象。**这是插件页面能访问宿主的唯一通道。**

#### 主题与用户信息（只读属性）

| 属性 | 类型 | 说明 |
|---|---|---|
| `bridge.dark` | bool | 是否深色主题 |
| `bridge.pageBackground` | color | 页面底色 |
| `bridge.windowBase` | color | 窗口底色 |
| `bridge.textColor` | color | 主文字色 |
| `bridge.textSecondary` | color | 次级文字色 |
| `bridge.primary` | color | 主色调 |
| `bridge.surfaceRaised` | color | 卡片/浮层底色 |
| `bridge.borderColor` | color | 边框色 |
| `bridge.userName` | string | 当前登录用户显示名 |
| `bridge.themeVersion` | int | 主题版本号，切换时递增 |
| `bridge.permissions` | QStringList | 本插件声明的权限，可据此显隐入口 |

主题切换时所有颜色属性会重新求值，QML 绑定自动更新。

#### 通用方法

| 方法 | 返回 | 说明 |
|---|---|---|
| `bridge.toast(text)` | bool | 右上角提示条 |
| `bridge.log(text)` | — | 写宿主日志 |
| `bridge.httpGet(url)` | string | **同步** GET，最长阻塞 5 秒 |
| `bridge.httpGetAsync(url)` | — | **异步** GET，结果走 `httpFinished` 信号 |

异步请求用法：
```qml
Connections {
    target: bridge
    function onHttpFinished(body, error) {
        if (error.length > 0 || body.length === 0) { return }
        var data = JSON.parse(body)
    }
}
bridge.httpGetAsync("https://api.example.com/data")
```

#### 数据 API（需在 `permissions` 声明）

**返回值与 Lua 侧的 `app.*` 完全一致**——都是 JSON 字符串。

| 方法 | 需要的权限 | 说明 |
|---|---|---|
| `bridge.getFriends()` | `friends` | 好友列表，返回 `{"status":"ok","data":{"total":N,"friends":[...]}}` |
| `bridge.getCurrentChat()` | `chat` | 当前会话 + 最近 50 条消息 |
| `bridge.sendMessage(uid, text)` | `send` | 发文本消息，每分钟 20 条上限 |
| `bridge.queryDb(sql)` | `db` | 只读查本地库（SELECT + 表白名单） |

**权限未声明时返回空字符串**，QML 侧判空即可：

```qml
function loadFriends() {
    var raw = bridge.getFriends()
    if (raw.length === 0) {
        // 没权限或调用失败
        statusText.text = "需要在 manifest 里声明 friends 权限"
        return
    }
    var root = JSON.parse(raw)
    if (root.status !== "ok") { return }
    var list = root.data.friends       // [{uid, name, nick, icon, status}]
    model.clear()
    for (var i = 0; i < list.length; ++i) { model.append(list[i]) }
}
```

#### 本地持久化

**每个插件独立一个 `data.json`**，存在插件自己目录下（`<pluginDir>/data.json`）。随插件一起被导入/删除，卸载插件即清空。

| 方法 | 返回 | 说明 |
|---|---|---|
| `bridge.saveData(key, value)` | bool | 保存键值，`value` 可为字符串/数字/布尔/数组/对象 |
| `bridge.loadData(key)` | variant | 读取，不存在返回 `undefined` |
| `bridge.removeData(key)` | bool | 删除某个键 |
| `bridge.clearData()` | bool | 清空该插件的全部数据 |

```qml
// 存
bridge.saveData("todos", [
    { "text": "写文档", "done": false },
    { "text": "测插件", "done": true }
])

// 取
var todos = bridge.loadData("todos")
if (todos !== undefined) {
    for (var i = 0; i < todos.length; ++i) { console.log(todos[i].text) }
}
```

**注意：**

- 数据是**整个 JSON 文件重写**，不是增量更新——写入频繁时（如每个按键）会有 IO 开销，建议节流
- `value` 必须是 JSON 可序列化的类型；`QJSValue` 函数、`QObject` 不能存
- 文件位置固定为 `<pluginDir>/data.json`，插件作者不需要自己管路径

### 9.5 导航图标（`navIcon`）

**导航栏左侧那个小图标由 `manifest.json` 的 `navIcon` 字段决定。**

```json
{
  "mount": "nav-page",
  "navTitle": "天气",
  "navIcon": "Cloud"      ← 就是这个
}
```

**Ela 的 3281 个图标全部可用**，直接用 `ElaIconType::IconName` 的枚举名。

#### 常见图标

| 名称 | 效果 | 适配场景 |
|---|---|---|
| `Globe` | 地球 | 网页、外部内容（**默认值**） |
| `Code` / `CodeBranch` | 代码 / 分支 | 开发工具、Git |
| `Music` | 音符 | 音乐、音频 |
| `Star` | 星星 | 收藏、精选 |
| `Bell` | 铃铛 | 通知、提醒 |
| `Image` | 图片 | 图库、壁纸 |
| `Book` | 书 | 文档、阅读 |
| `File` | 文件 | 文件管理 |
| `Comments` | 气泡 | 聊天、讨论 |
| `Gear` | 齿轮 | 设置、配置 |
| `Rss` | RSS | 订阅、资讯 |
| `Clock` | 时钟 | 时间、计时 |
| `Cloud` | 云 | 天气、同步 |
| `List` | 列表 | 清单、待办 |
| `TableCells` | 表格 | 数据、表格 |
| `ChartSimple` | 图表 | 统计、可视化 |
| `Coffee` / `MugHot` | 咖啡 | 咖啡因追踪、饮品 |
| `Camera` | 相机 | 照片、摄影 |
| `Map` / `LocationDot` | 地图 / 定位 | 位置、出行 |
| `Bookmark` | 书签 | 收藏夹 |
| `Cart` / `Basket` | 购物车 | 购物清单 |
| `Gamepad` | 手柄 | 游戏 |
| `Heart` | 心 | 喜欢、健康 |
| `Calendar` / `CalendarDays` | 日历 | 日程、计划 |
| `NoteSticky` | 便签 | 笔记 |
| `Wrench` | 扳手 | 工具、设置 |
| `Rocket` | 火箭 | 启动、加速 |
| `Terminal` | 终端 | 命令行 |

#### 查找更多图标

完整清单在 Ela 的枚举文件里：

```
D:\study\code\ElaWidgetTools\ElaWidgetTools\ElaDef.h
   → 搜 "enum IconName"
   → 3281 个条目，格式 `图标名 = 0x编码`
```

或用 Ela 的示例程序 **ElaWidgetToolsExample → 图标页**，可视化浏览后再复制名字。

#### 匹配规则

| 输入 | 结果 |
|---|---|
| `Cloud`（精确匹配枚举名） | ✅ 云图标 |
| `cloud`（小写） | ✅ 也能用——**大小写不敏感** |
| `Table` / `Chart`（旧别名） | ✅ 映射到 `TableCells` / `ChartSimple` |
| 完全不存在（如 `Cloudy`） | ⚠️ 退回 `Globe`，**日志会写警告**便于排查 |

> 早期版本只开放 17 个图标名；现已改为按 Ela 的 `Q_ENUM` 全量查找，
> 旧插件用的名字全部继续有效，无需修改。

**注意**：图标名必须是**合法 C++ 标识符**——字母开头，只含字母数字和下划线，
不能有空格、连字符、中文。`cloud-showers` ❌，`CloudShowers` ✅。

### 9.6 透明背景的限制（重要）

`QQuickWidget` 嵌在 QWidget 里时，**透明背景有硬限制**：

| 做法 | 结果 |
|---|---|
| 不设任何属性 | 显示黑色底 |
| `setClearColor(Qt::transparent)` | 仍是黑色（下面控件透不上来） |
| 加上 `WA_TranslucentBackground` + `WA_AlwaysStackOnTop` | ✅ 透明生效，但**窗口会闪一下** |

宿主已配置好透明三件套，所以：

- **QML 根节点保持透明**（用 `Item`，不要用带 `color` 的 `Rectangle`）
- 内容区用半透明卡片承载（见 0.4 节）
- **壁纸明暗不可控**，文字直接压在壁纸上会看不清

### 9.7 加载时机与已知现象

| 项 | 说明 |
|---|---|
| **懒加载** | 首次点击导航项时才创建 QQuickWidget，不点不占内存 |
| **首次打开会闪一下** | QQuickWidget 创建时重建原生渲染表面，这是 Qt 的固有行为，无法消除 |
| **内存开销** | 每个 widget 插件会拉起 QML 运行时，约 20-40 MB |

### 9.8 完整示例

下面是一个符合规范的页面骨架：**标题左上角 + 内容自由扩展**。
可以直接复制改内容。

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

            // ---- 页头：标题左上角 ----
            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                ColumnLayout {
                    spacing: 2
                    Text {
                        text: "我的页面"
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        color: bridge.textColor
                    }
                    Text {
                        text: "一句话说明这个页面做什么"
                        font.pixelSize: 12
                        color: bridge.textSecondary
                    }
                }

                Item { Layout.fillWidth: true }

                // 右上角全局操作
                Rectangle {
                    Layout.preferredWidth: 84
                    Layout.preferredHeight: 34
                    radius: 8
                    color: bridge.primary

                    Text {
                        anchors.centerIn: parent
                        text: "操作"
                        font.pixelSize: 13
                        color: bridge.dark ? "#1A1A1A" : "#FFFFFF"
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: bridge.toast("点到了")
                    }
                }
            }

            // ---- 内容区：自由扩展 ----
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
                        text: "区块标题"
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: bridge.textColor
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "标签"
                            font.pixelSize: 13
                            color: bridge.textSecondary
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: bridge.userName
                            font.pixelSize: 15
                            color: bridge.textColor
                        }
                    }
                }
            }

            // 更多区块按需追加，块间 16 px
            Item { Layout.preferredHeight: 8 }
        }
    }
}
```

---

## 10. 其余类型格式速查

### 10.1 theme（`theme.json`）

```json
{
  "light": { "WindowBase": "#FFFFFF", "PrimaryNormal": "#2E7D4F" },
  "dark":  { "WindowBase": "#121A14", "PrimaryNormal": "#5BB380" }
}
```

- 槽位名必须与 `ThemeProvider::colorNameMap()` 一致，共 43 个
- 未知键会被忽略并记日志，不影响其余键生效
- 常用槽位：`WindowBase`、`BasicBase`、`BasicText`、`BasicBorder`、`PrimaryNormal/Hover/Press`、`PopupBase`、`DialogBase`、`StatusDanger`

### 10.2 wallpaper（`source.json`）

```json
{
  "provider": "显示名",
  "items": [
    { "id": "unique.id", "name": "显示名", "group": "分组", "url": "https://图片接口" }
  ]
}
```

`id` 与 `url` 缺一不可。

| 字段 | 说明 |
|---|---|
| `id` | 全局唯一标识，用于持久化「上次选的哪张」 |
| `name` | 设置页显示的选项名 |
| `group` | 设置页下拉里的分组名，同组排在一起 |
| `url` | **必须是直接返回图片的接口**（响应体是图片字节，不能是 HTML 页面） |

**推荐用每次请求返回不同图片的接口**，这样「换一张」才有变化。下载失败或解码失败的项不显示，不影响其他项。详见 0.5.4。

### 10.3 page-data（`page.json`）

```json
{
  "title": "页面标题",
  "icon": "CodeBranch",
  "group": "社交动态",
  "source": {
    "type": "http-json",
    "url": "https://api.example.com/list",
    "listPath": "data.items",
    "fields": {
      "title": "name",
      "subtitle": "language",
      "description": "desc",
      "link": "html_url"
    }
  }
}
```

| 字段 | 说明 |
|---|---|
| `listPath` | 点号分隔的路径；为空取响应本身 |
| `fields` | 同样支持点号路径；`title` 必填，无标题条目被跳过 |
| `icon` | `Globe` `Code` `CodeBranch` `Music` `Star` `Bell` `Image` `Book` `File` `Comments` `Gear` `Rss` |

当前限制：只支持对象数组、无分页、无鉴权、`cover` 未实现。

### 10.4 bubble-style（`bubble.json`）

```json
{
  "name": "样式名",
  "light": {
    "other": {
      "background": "rgba(255,255,255,0.42)",
      "randomColors": ["#e3712c"],
      "textColor": "#1A1A1A",
      "radius": 14,
      "paddingX": 13,
      "paddingY": 9,
      "borderWidth": 1,
      "borderColor": "rgba(255,255,255,0.60)",
      "borderSide": 0,
      "shadow": { "blur": 6, "offsetY": 2, "color": "rgba(0,0,0,0.08)" },
      "fontSize": 14
    },
    "self": { }
  },
  "dark": { }
}
```

- `light` 必填，`dark` 缺省时沿用 `light`
- `background` 支持 `#RRGGBB` / `rgba()` / `linear-gradient(...)` / `random`
- `background: "random"` 时从 `randomColors` 随机取色
- `backgroundImage` 相对**插件目录**，优先于 `background`，会整体拉伸（无 9-slice），见 0.5.3

### 10.5 shortcut（`shortcuts.json`）

```json
{
  "bindings": [
    { "keys": "Ctrl+1", "action": "open_page", "arg": "chat" },
    { "keys": "Ctrl+Shift+D", "action": "switch_theme", "arg": "dark" }
  ]
}
```

可用 `action`：`open_page`（arg: `chat`/`contacts`/`notice`/`dynamics`/`music`/`editor`/`settings`/`about`）、`switch_theme`（arg: `dark`/`light`）、`window_center`、`window_minimize`。

### 10.6 notify-rule（`rules.json`）

```json
{
  "quietHours": { "start": "22:00", "end": "08:00" },
  "priorityKeywords": ["紧急", "重要", "urgent"]
}
```

- 免打扰时段内不弹通知，支持跨零点
- 命中关键词的消息**任何时候都放行**

### 10.7 sticker（图片目录）

manifest 的 `entry` 指向图片目录：

```json
{ "type": "sticker", "entry": "images" }
```

| 项 | 规则 |
|---|---|
| 支持的图片格式 | **只认 `png` / `jpg` / `jpeg` / `gif` / `webp`** |
| 目录层级 | **只扫一层**，子目录里的图不会被加载 |
| 排序 | 按文件名升序，建议加数字前缀（`01-happy.png`） |
| 空目录 | 目录不存在或没图 → 整个插件不加载 |

图片以 `[sticker:插件id/文件名]` 的文本标记发送。双方都装了同一表情包才渲染成图片。

**命名要注意**：文件名会出现在标记里，**不要用空格和特殊字符**，建议纯英文 + 数字 + 连字符。详见 0.5.2。

### 10.8 page（无入口文件）

```json
{ "type": "page", "builtin": true }
```

只控制**内置页面**导航项显隐，页面代码在主程序内。内置可开关的 id：`com.foolchat.page.editor`、`com.foolchat.page.music`、`com.foolchat.page.blog`。

---

## 11. 调试与排错

### 11.1 插件加载失败

插件中心卡片右下角显示 **「加载失败」**，鼠标悬停看完整原因。常见原因：

| 现象 | 原因 |
|---|---|
| 脚本语法错误 | Lua 语法问题，错误信息带行号 |
| 脚本缺少全局表 plugin | 没定义 `plugin = {...}` |
| plugin.name 为空 | `plugin.name` 没写 |
| invoke() not defined | 没定义 `invoke` 函数 |
| 工具名 X 已被占用 | 与内置工具或别的插件重名 |
| 要求宿主版本 X，当前 Y | `minAppVersion` 过高 |
| 无法打开脚本 | `entry` 路径写错 |
| 是 widget 插件但缺少 mount | widget 必须声明 `mount` |
| QML 文件不存在 | widget 的 `entry` 路径写错 |
| 未实现任何事件钩子函数 | event-hook 至少要实现一个钩子 |

### 11.2 运行期错误

查看 `%APPDATA%/FoolChat/log/foolchat_YYYYMMDD.log`：

```
[lua] 插件调用 httpGet 缺少权限 http（插件 id com.yourname.widget.x）
Lua 插件执行出错：...
脚本 timeout
事件钩子执行出错：com.yourname.widget.x / onMessageReceived → hook timeout
事件钩子插件连续超时 5 次，已自动禁用：com.yourname.widget.x
QML 运行期错误：/path/to/page.qml
```

### 11.3 常见现象

| 现象 | 原因 / 处理 |
|---|---|
| 插件页黑底 | QML 根节点用了 `Rectangle { color: ... }`，改用 `Item` 保持透明 |
| 插件页文字看不清 | 没加半透明背板，见 9.6 |
| 首次点插件页闪一下 | QQuickWidget 固有限制，无法消除 |
| 切了窗口效果后插件页异常 | 重启程序恢复 |
| 插件启用后界面没变化 | 部分类型需重启（`lua-tool`、`message-filter` 早期版本） |

### 11.4 权限拒绝

未声明权限时 API 返回：

```json
{"status":"error","reason":"permission denied: friends"}
```

不会抛 Lua 异常，脚本可继续执行。

---

## 12. 开发检查清单

**规范（第 0 节）**

- [ ] `id` 是 `com.<GitHub用户名>.<功能>`，**没有占用 `com.foolchat.*`**
- [ ] **插件目录名等于 `id`**，外面没有多余包装文件夹
- [ ] `defaultEnabled` 是 `false`（theme / wallpaper 除外）
- [ ] 目录里直接就是 `manifest.json`，没有多套一层

**通用**

- [ ] `type` 是十二种之一
- [ ] `entry` 指向真实存在的文件
- [ ] `minAppVersion` 不高于宿主版本
- [ ] 配了 `icon` 的话，文件真实存在且是方形（推荐 96×96 PNG）

**图片资源**

- [ ] 所有图片路径都相对插件目录，**没有绝对路径**
- [ ] 表情包图片只用 `png/jpg/jpeg/gif/webp`，且直接放在 `entry` 目录下（不嵌套子目录）
- [ ] 表情包文件名不含空格和特殊字符
- [ ] 气泡 `backgroundImage` 是可拉伸纹理，不是有具体形状的图
- [ ] 壁纸 `url` 返回的是图片字节，不是 HTML 页面

**lua-tool**

- [ ] `plugin.name` 不与内置工具重名
- [ ] 用到的 `app.*` 都在 `permissions` 里声明
- [ ] `invoke` 返回字符串，格式为 `{"status":"ok"|"error",...}`
- [ ] 没有死循环、没有长时间计算（上限 2 秒）
- [ ] 字符串回传前做了 JSON 转义
- [ ] 用 `app.log` 打关键日志便于排查

**event-hook**

- [ ] 至少实现一个钩子函数，否则加载失败
- [ ] 钩子内不做耗时操作（上限 100 ms，连续超时 5 次自动禁用）
- [ ] 需要网络/大量计算时改用 `lua-tool`

**widget**

- [ ] 声明了 `mount`，是四个之一
- [ ] `chat-toolbar` 挂载点的控件固定 28×28，只放图标按钮
- [ ] QML 根节点用 `Item`，保持透明
- [ ] **布局是「标题左上角 + 内容自由扩展」**（见 0.4）
- [ ] 标题 20 px `DemiBold`，副标题 12 px，左对齐
- [ ] 内容宽度 `Math.min(parent.width - 96, 720)` 居中
- [ ] **内容套半透明卡片**（深色 `rgba(0.10,0.10,0.11,0.75)` / 浅色 `rgba(1,1,1,0.85)`），圆角 16
- [ ] **颜色全部走 `bridge.*`**，不写死色值
- [ ] **按钮/输入框/下拉全部自绘**，不用原生 `Button` / `ComboBox` / `TextField`
- [ ] 字号：卡片标题 15 / 正文 13 / 说明 12；大号数值 72–88 px `Light`
- [ ] 异步操作有「空 / 加载中 / 错误 / 有数据」四态
- [ ] `Canvas` 等自绘内容在 `bridge.themeChanged` 里 `requestPaint()`
- [ ] 用 `bridge.log` 打关键日志便于排查
- [ ] 用了 `QtQuick.Effects` 等非默认模块时，确认部署环境有对应 DLL
