#include "shortcutplugin.h"
#include "Logger.h"
#include "pluginmgr.h"
#include "shortcutsettings.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QShortcut>
#include <QWidget>

ShortcutPluginMgr::ShortcutPluginMgr(QObject* parent)
    : QObject(parent)
{
    s_instance = this;
}

ShortcutPluginMgr::~ShortcutPluginMgr()
{
    uninstall();
    if (s_instance == this) {
        s_instance = nullptr;
    }
}

ShortcutPluginMgr* ShortcutPluginMgr::s_instance = nullptr;

ShortcutPluginMgr* ShortcutPluginMgr::instance()
{
    return s_instance;
}

void ShortcutPluginMgr::uninstall()
{
    for (QShortcut* sc : _shortcuts) {
        if (sc != nullptr) {
            sc->setEnabled(false);
            sc->deleteLater();
        }
    }
    _shortcuts.clear();
}

void ShortcutPluginMgr::install(QWidget* host)
{
    if (host == nullptr) {
        return;
    }
    _host = host;
    reload(host);
}

void ShortcutPluginMgr::reload(QWidget* host)
{
    uninstall();

    // 快捷键整体归 shortcut 插件管：一个都没启用时，7 个内置动作也不注册，
    // 否则设置页藏起来了、按键却还在生效，用户会以为关不掉。
    bool anyEnabled = false;
    for (const PluginManifest& m : PluginMgr::GetInstance()->plugins()) {
        if (m.type == PluginType::Shortcut && m.enabled) {
            anyEnabled = true;
            break;
        }
    }
    if (!anyEnabled) {
        LOG_INFO("未启用快捷键插件，跳过按键注册");
        return;
    }

    // 每个动作的按键来自 ShortcutSettings：用户配置优先，否则出厂默认
    for (const ShortcutAction& a : ShortcutSettings::actions()) {
        const QString keys = ShortcutSettings::keysFor(a.key);
        if (keys.isEmpty()) {
            continue;   // 用户取消绑定
        }
        const QKeySequence seq(keys);
        if (seq.isEmpty()) {
            LOG_WARN("快捷键无法解析：" + keys.toStdString());
            continue;
        }

        auto* sc = new QShortcut(seq, host);
        sc->setContext(Qt::WindowShortcut);
        const QString action = a.action;
        const QString arg = a.arg;
        connect(sc, &QShortcut::activated, this, [this, action, arg, keys]() {
            LOG_INFO("快捷键触发：" + keys.toStdString() + " -> " + action.toStdString());
            emit sigAction(action, arg);
        });
        _shortcuts.append(sc);
        LOG_INFO("已注册：" + keys.toStdString() + " -> " + action.toStdString());
    }

    // 兼容旧插件：插件里声明的按键在用户未配置时生效
    auto mgr = PluginMgr::GetInstance();
    for (const PluginManifest& m : mgr->plugins()) {
        if (m.type != PluginType::Shortcut || !m.enabled) {
            continue;
        }
        const QString path = m.dirPath + QLatin1Char('/') + m.entry;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        f.close();
        if (!doc.isObject()) {
            continue;
        }

        const QJsonArray bindings = doc.object().value(QLatin1String("bindings")).toArray();
        for (const QJsonValue& v : bindings) {
            const QJsonObject b = v.toObject();
            const QString keys = b.value(QLatin1String("keys")).toString();
            const QString action = b.value(QLatin1String("action")).toString();
            const QString arg = b.value(QLatin1String("arg")).toString();
            if (keys.isEmpty() || action.isEmpty()) {
                continue;
            }
            const QKeySequence seq(keys);
            if (seq.isEmpty()) {
                continue;
            }
            auto* sc = new QShortcut(seq, host);
            sc->setContext(Qt::WindowShortcut);
            connect(sc, &QShortcut::activated, this, [this, action, arg]() {
                emit sigAction(action, arg);
            });
            _shortcuts.append(sc);
        }
    }

    LOG_INFO("快捷键已安装，共 " + std::to_string(_shortcuts.size()) + " 个");
}