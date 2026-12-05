#ifndef QMLBRIDGE_H
#define QMLBRIDGE_H

#include <QColor>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

/**
 * QML 与 C++ 的数据桥接
 *
 * 作为 context property 注入 QML，插件通过 bridge.xxx 访问宿主能力。
 * 主题色用 Q_PROPERTY 暴露，主题切换时发 themeChanged 让 QML 重新绑定。
 *
 * 当前是最小验证版本，只开放主题色与几个只读信息；
 * 完整版会复用 PluginApiBridge 的数据通道。
 */
class QmlBridge : public QObject
{
    Q_OBJECT
    /** 主题模式：true 为深色 */
    Q_PROPERTY(bool dark READ isDark NOTIFY themeChanged)
    /** 窗口底色 */
    Q_PROPERTY(QColor windowBase READ windowBase NOTIFY themeChanged)
    /**
     * 页面底色
     *
     * QQuickWidget 嵌在 QWidget 里无法真透明（Qt 文档明确的限制），
     * 所以插件页必须自己铺实色底。这个值跟随主题，与内置页一致。
     */
    Q_PROPERTY(QColor pageBackground READ pageBackground NOTIFY themeChanged)
    /** 主文字色 */
    Q_PROPERTY(QColor textColor READ textColor NOTIFY themeChanged)
    /** 次级文字色 */
    Q_PROPERTY(QColor textSecondary READ textSecondary NOTIFY themeChanged)
    /** 主色调 */
    Q_PROPERTY(QColor primary READ primary NOTIFY themeChanged)
    /** 卡片/浮层底色 */
    Q_PROPERTY(QColor surfaceRaised READ surfaceRaised NOTIFY themeChanged)
    /** 边框色 */
    Q_PROPERTY(QColor borderColor READ borderColor NOTIFY themeChanged)
    /**
     * 主题版本号，每次主题切换递增
     *
     * QML 里形如 bridge.dark ? a : b 的绑定只依赖 dark 的 NOTIFY，
     * 颜色函数的返回值变化不会触发重算。需要强制刷新的地方读这个值。
     */
    Q_PROPERTY(int themeVersion READ themeVersion NOTIFY themeChanged)
    /** 当前登录用户昵称，未登录为空 */
    Q_PROPERTY(QString userName READ userName NOTIFY userChanged)

public:
    explicit QmlBridge(QObject* parent = nullptr);

    bool isDark() const;
    int themeVersion() const { return _themeVersion; }
    QColor windowBase() const;
    QColor pageBackground() const;
    QColor textColor() const;
    QColor textSecondary() const;
    QColor primary() const;
    QColor surfaceRaised() const;
    QColor borderColor() const;
    QString userName() const;

    /** QML 调用：弹一个右上角提示，返回是否成功 */
    Q_INVOKABLE bool toast(const QString& text);
    /** QML 调用：打日志，便于调试插件 */
    Q_INVOKABLE void log(const QString& text);

    /**
     * QML 调用：受限 HTTP GET，返回响应体原文
     *
     * 域名白名单与超时走 config.ini 的 [plugin.http]，与 Lua 侧共用同一套策略。
     * 失败时返回空串，错误原因写日志（QML 侧只需判断空串）。
     * 注意这是同步阻塞调用，最长阻塞 timeout_ms。
     */
    Q_INVOKABLE QString httpGet(const QString& url);

    /** QML 调用：异步 HTTP GET，结果通过 httpFinished 返回，不阻塞界面 */
    Q_INVOKABLE void httpGetAsync(const QString& url);

    // ---- 数据 API：复用 PluginApiBridge，与 Lua 侧同一套规则 ----
    // 返回 JSON 字符串（QML 侧 JSON.parse 即可），格式与 app.* 完全一致。

    /** 好友列表（不含备注/签名），需权限 friends */
    Q_INVOKABLE QString getFriends();
    /** 当前打开的会话 + 最近 50 条消息，需权限 chat */
    Q_INVOKABLE QString getCurrentChat();
    /** 向好友发文本消息，每分钟 20 条上限，需权限 send */
    Q_INVOKABLE QString sendMessage(int uid, const QString& text);
    /** 只读查询本地库（SELECT + 表白名单），需权限 db */
    Q_INVOKABLE QString queryDb(const QString& sql);

    // ---- 本地持久化：每个插件一个 JSON 文件 ----

    /**
     * 保存键值对，value 为任意 JSON 可序列化的内容
     * 存到 <插件目录>/data.json，随插件一起被导入/删除
     */
    Q_INVOKABLE bool saveData(const QString& key, const QVariant& value);
    /** 读取键值，不存在或读失败返回空 QVariant */
    Q_INVOKABLE QVariant loadData(const QString& key);
    /** 删除某个键 */
    Q_INVOKABLE bool removeData(const QString& key);
    /** 清空该插件的所有数据 */
    Q_INVOKABLE bool clearData();

    /** 该插件的权限列表，QML 可据此隐藏无权限的入口 */
    Q_PROPERTY(QStringList permissions READ permissions CONSTANT)
    QStringList permissions() const { return _permissions; }

    /** 由 WidgetPluginMgr 在创建控件时注入插件信息 */
    void setPluginContext(const QString& pluginId, const QString& dataDir,
                          const QStringList& permissions);
Q_SIGNALS:
    /** 异步 HTTP 完成：body 为空表示失败，error 给出原因 */
    void httpFinished(const QString& body, const QString& error);

Q_SIGNALS:
    /** 主题切换，QML 侧所有颜色绑定会重新求值 */
    void themeChanged();
    /** 登录用户变化 */
    void userChanged();

private:
    /** 监听 UiTokens 的主题信号并转发 */
    void hookTheme();
    /** 数据持久化文件的绝对路径，插件信息未注入时为空 */
    QString dataFilePath() const;
    /** 读整个数据 JSON，失败返回空对象 */
    QJsonObject readDataFile() const;
    /** 写整个数据 JSON，返回是否成功 */
    bool writeDataFile(const QJsonObject& obj) const;
    /** 是否有某项权限 */
    bool hasPermission(const QString& name) const;

    /** 异步请求用，随 bridge 一起销毁 */
    QNetworkAccessManager _nam;
    /** 主题切换计数，QML 读它强制刷新绑定 */
    int _themeVersion{0};
    /** 所属插件 id，限流与日志用 */
    QString _pluginId;
    /** 插件目录，data.json 落在这里 */
    QString _pluginDir;
    /** 该插件的权限列表 */
    QStringList _permissions;
};

#endif // QMLBRIDGE_H
