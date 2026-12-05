#include "bubblestyle.h"

#include "pluginmgr.h"
#include "Logger.h"

#include <memory>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSettings>
#include <QTimer>

namespace {

const char* kActiveKey = "plugins/activeBubbleStyle";

// 读 JSON 对象，失败返回空
QJsonObject readJson(const QString& path, QString& error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("无法打开 %1").arg(path);
        return {};
    }
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    f.close();
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        error = QStringLiteral("%1 解析失败：%2").arg(path, pe.errorString());
        return {};
    }
    return doc.object();
}

// 解析单侧样式；缺省字段保持结构体默认值
void parseSide(const QJsonObject& obj, BubbleSideStyle& out)
{
    if (obj.isEmpty()) {
        return;
    }
    out.background = obj.value(QLatin1String("background")).toString(out.background);

    // 随机色池：插件自己决定用哪些颜色
    const QJsonArray colors = obj.value(QLatin1String("randomColors")).toArray();
    out.randomColors.clear();
    for (const QJsonValue& v : colors) {
        const QString text = v.toString().trimmed();
        if (!text.isEmpty()) {
            out.randomColors.append(text);
        }
    }
    out.backgroundImage = obj.value(QLatin1String("backgroundImage")).toString();
    out.textColor = obj.value(QLatin1String("textColor")).toString(out.textColor);
    out.radius = obj.value(QLatin1String("radius")).toInt(out.radius);
    out.paddingX = obj.value(QLatin1String("paddingX")).toInt(out.paddingX);
    out.paddingY = obj.value(QLatin1String("paddingY")).toInt(out.paddingY);
    out.borderWidth = obj.value(QLatin1String("borderWidth")).toInt(out.borderWidth);
    out.borderColor = obj.value(QLatin1String("borderColor")).toString();
    out.borderSide = obj.value(QLatin1String("borderSide")).toInt(out.borderSide);
    out.fontSize = obj.value(QLatin1String("fontSize")).toInt(out.fontSize);

    // 四角独立圆角：缺省 -1 表示沿用 radius
    const QJsonObject r = obj.value(QLatin1String("radiusCorners")).toObject();
    if (!r.isEmpty()) {
        out.radiusTopLeft = r.value(QLatin1String("topLeft")).toInt(-1);
        out.radiusTopRight = r.value(QLatin1String("topRight")).toInt(-1);
        out.radiusBottomLeft = r.value(QLatin1String("bottomLeft")).toInt(-1);
        out.radiusBottomRight = r.value(QLatin1String("bottomRight")).toInt(-1);
    }

    const QJsonObject sh = obj.value(QLatin1String("shadow")).toObject();
    if (!sh.isEmpty()) {
        out.shadowBlur = sh.value(QLatin1String("blur")).toInt(0);
        out.shadowOffsetY = sh.value(QLatin1String("offsetY")).toInt(0);
        out.shadowColor = sh.value(QLatin1String("color")).toString();
    }
}

} // namespace

BubbleStyleMgr::BubbleStyleMgr(QObject* parent)
    : QObject(parent)
{
}

BubbleStyleMgr* BubbleStyleMgr::instance()
{
    static BubbleStyleMgr s_instance;
    return &s_instance;
}

bool BubbleStyleMgr::readStyle(const PluginManifest& manifest, BubbleStyle& out, QString& error)
{
    const QString path = manifest.dirPath + QLatin1Char('/') + manifest.entry;
    const QJsonObject root = readJson(path, error);
    if (root.isEmpty()) {
        return false;
    }

    BubbleStyle s;
    s.id = manifest.id;
    s.name = root.value(QLatin1String("name")).toString(manifest.name);
    s.dirPath = manifest.dirPath;

    // 亮色必填，暗色可选
    const QJsonObject light = root.value(QLatin1String("light")).toObject();
    if (light.isEmpty()) {
        error = QStringLiteral("%1 缺少 light 配置").arg(path);
        return false;
    }
    parseSide(light.value(QLatin1String("self")).toObject(), s.lightSelf);
    parseSide(light.value(QLatin1String("other")).toObject(), s.lightOther);

    const QJsonObject dark = root.value(QLatin1String("dark")).toObject();
    if (!dark.isEmpty()) {
        s.hasDark = true;
        s.darkSelf = s.lightSelf;
        s.darkOther = s.lightOther;
        parseSide(dark.value(QLatin1String("self")).toObject(), s.darkSelf);
        parseSide(dark.value(QLatin1String("other")).toObject(), s.darkOther);
    }
    else {
        s.darkSelf = s.lightSelf;
        s.darkOther = s.lightOther;
    }

    s.valid = true;
    out = s;
    return true;
}

void BubbleStyleMgr::reload()
{
    // 先构造到临时列表再整体交换，不要原地 clear()：
    // 已存在的气泡持有 _styles 内部元素的引用（sideStyle()），
    // 原地清空会让这些引用立刻悬空 → 重绘时崩溃。
    QList<BubbleStyle> fresh;
    auto* mgr = PluginMgr::GetInstance().get();
    for (const PluginManifest& m : mgr->plugins()) {
        // 停用的插件不解析：省掉一次 JSON 读取与对象构造，
        // 也让设置页的「气泡样式」下拉框不出现已停用的选项
        if (m.type != PluginType::BubbleStyle || !m.enabled) {
            continue;
        }
        BubbleStyle s;
        QString error;
        if (!readStyle(m, s, error)) {
            LOG_WARN("气泡样式解析失败：" + error.toStdString());
            continue;
        }
        fresh.append(s);
    }

    // 旧列表不能立刻析构：发信号后各气泡会在槽里重新取样式，
    // 这期间若还有控件在用旧引用就会崩。这里把旧列表挂到事件循环后再释放。
    auto old = std::make_shared<QList<BubbleStyle>>();
    old->swap(_styles);
    _styles = fresh;

    // 先把所有状态准备好，再发信号：
    // 信号的接收方（气泡）会在槽里立刻调用 sideStyle()，此时必须能拿到完整数据。
    _fallbackReady = false;
    _cachedActiveId.clear();
    // 预热默认样式，避免槽里第一次调用时在 const 方法中改成员
    (void)currentRef();

    LOG_INFO("气泡样式扫描完成，共 " + std::to_string(_styles.size()) + " 个");
    emit sigStyleChanged();

    // 延迟到下一轮事件循环再释放旧数据，给所有气泡留出重绘时间
    QTimer::singleShot(0, [old]() { /* old 在此析构 */ });
}

BubbleStyle BubbleStyleMgr::builtinDefault()
{
    BubbleStyle s;
    s.id.clear();
    s.name = QStringLiteral("默认");
    s.valid = true;

    // 与改造前的写死配色保持一致
    s.lightOther.background = QStringLiteral("#FFFFFF");
    s.lightOther.textColor = QStringLiteral("#1A1A1A");
    s.lightSelf.background = QStringLiteral("#D9EAFA");
    s.lightSelf.textColor = QStringLiteral("#1A1A1A");

    s.darkOther.background = QStringLiteral("#3C3C3C");
    s.darkOther.textColor = QStringLiteral("#FFFFFF");
    s.darkSelf.background = QStringLiteral("#2E5F8F");
    s.darkSelf.textColor = QStringLiteral("#FFFFFF");
    s.hasDark = true;
    return s;
}

BubbleStyle BubbleStyleMgr::current() const
{
    return currentRef();
}

const BubbleStyle& BubbleStyleMgr::currentRef() const
{
    const QString id = activeId();
    if (!id.isEmpty()) {
        for (const BubbleStyle& s : _styles) {
            if (s.id == id) {
                return s;   // 指向 _styles 内部元素，生命周期与管理器一致
            }
        }
    }
    // 没有选中 / 选中的插件被删或解析失败：回落到内置默认。
    // 默认样式缓存在成员里，保证返回的引用稳定。
    if (!_fallbackReady || _cachedActiveId != id) {
        _fallback = builtinDefault();
        _cachedActiveId = id;
        _fallbackReady = true;
    }
    return _fallback;
}

QString BubbleStyleMgr::activeId() const
{
    QSettings settings(QCoreApplication::applicationDirPath() + QStringLiteral("/ui_settings.ini"),
                       QSettings::IniFormat);
    return settings.value(QLatin1String(kActiveKey)).toString();
}

void BubbleStyleMgr::setActive(const QString& id)
{
    QSettings settings(QCoreApplication::applicationDirPath() + QStringLiteral("/ui_settings.ini"),
                       QSettings::IniFormat);
    settings.setValue(QLatin1String(kActiveKey), id);
    _fallbackReady = false;
    emit sigStyleChanged();
}

const BubbleSideStyle& BubbleStyleMgr::sideFor(const BubbleStyle& style, bool dark, bool self) const
{
    if (dark) {
        return self ? style.darkSelf : style.darkOther;
    }
    return self ? style.lightSelf : style.lightOther;
}
