#ifndef BUBBLESTYLE_H
#define BUBBLESTYLE_H

#include "plugin_api.h"

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

/**
 * 单侧气泡样式（自己发的 / 对方发的各一份）
 *
 * 所有字段都可选，缺省时回落到内置默认值。
 * 颜色支持 "#RRGGBB"、"#AARRGGBB"、"rgba(r,g,b,a)" 和
 * "linear-gradient(角度,色1,色2)" 两种写法。
 */
struct BubbleSideStyle
{
    QString background;      // 纯色 / rgba / linear-gradient / "random"
    // "random" 模式下的候选色池（每条消息随机取一个）；为空时用宿主默认七色
    QStringList randomColors;
    QString backgroundImage; // 相对插件目录的图片路径，为空表示不用图
    QString textColor;       // 文字色
    int radius = 13;         // 统一圆角
    int radiusTopLeft = -1;  // 四角独立圆角，-1 表示用 radius
    int radiusTopRight = -1;
    int radiusBottomLeft = -1;
    int radiusBottomRight = -1;
    int paddingX = 10;       // 左右内边距
    int paddingY = 8;        // 上下内边距
    int borderWidth = 0;     // 描边宽度
    QString borderColor;     // 描边颜色
    int borderSide = 0;      // 0=全边 1=仅左 2=仅右
    int shadowBlur = 0;      // 阴影模糊半径，0 表示无阴影
    int shadowOffsetY = 0;   // 阴影 Y 偏移
    QString shadowColor;     // 阴影颜色
    int fontSize = 14;       // 字号（像素）
};

/**
 * 一套气泡样式（亮色 + 暗色两套）
 */
struct BubbleStyle
{
    QString id;                 // 插件 id
    QString name;               // 展示名
    QString dirPath;            // 插件目录（解析背景图相对路径用）
    BubbleSideStyle lightSelf;  // 亮色：自己
    BubbleSideStyle lightOther; // 亮色：对方
    BubbleSideStyle darkSelf;   // 暗色：自己
    BubbleSideStyle darkOther;  // 暗色：对方
    bool hasDark = false;       // 是否提供了暗色配置
    bool valid = false;
};

/**
 * 气泡样式插件管理器
 *
 * 扫描 plugins/ 下 type=bubble-style 的插件，解析各自的 bubble.json。
 * 宿主只读取 JSON，不执行插件代码。
 * 当前生效的样式由 settings 里的 plugins/activeBubbleStyle 决定。
 */
class BubbleStyleMgr : public QObject
{
    Q_OBJECT
public:
    static BubbleStyleMgr* instance();

    /** 重新扫描所有气泡样式插件并解析其配置 */
    void reload();

    /** 所有解析成功的样式（按插件名排序） */
    const QList<BubbleStyle>& all() const { return _styles; }

    /** 当前生效的样式（值语义，可安全持有） */
    BubbleStyle current() const;

    /**
     * 当前生效样式在内部的稳定存储位置（引用语义）。
     * 气泡在 paintEvent 里高频取样式，必须拿到生命周期稳定的引用，
     * 不能用 current() 的临时对象——那会立刻悬空。
     * 样式变化后由 reload()/setActive() 刷新该缓存。
     */
    const BubbleStyle& currentRef() const;

    /** 设置当前生效样式（传空串恢复默认） */
    void setActive(const QString& id);
    QString activeId() const;

    /** 解析单个插件的 bubble.json；失败时 error 给出原因 */
    static bool readStyle(const PluginManifest& manifest, BubbleStyle& out, QString& error);

    /** 按主题模式取对应的一侧样式 */
    const BubbleSideStyle& sideFor(const BubbleStyle& style, bool dark, bool self) const;

    /** 内置默认样式（无插件时使用） */
    static BubbleStyle builtinDefault();

signals:
    /** 样式切换后发出，气泡据此重绘 */
    void sigStyleChanged();

private:
    explicit BubbleStyleMgr(QObject* parent = nullptr);

    QList<BubbleStyle> _styles;
    mutable BubbleStyle _fallback;    // 当前无插件 / 插件失效时的默认样式
    mutable QString _cachedActiveId;  // _fallback 对应的 activeId 缓存
    mutable bool _fallbackReady = false;
};

#endif // BUBBLESTYLE_H
