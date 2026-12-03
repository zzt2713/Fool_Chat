#ifndef VERSIONCHECKER_H
#define VERSIONCHECKER_H

#include <QObject>
#include <QString>

class QNetworkAccessManager;

/**
 * 版本检测器：查询 GitHub 最新 Release，与当前版本比较
 *
 * 走 GitHub REST API（公开仓库无需 token），未认证调用每小时限 60 次，
 * 因此只在用户主动点击检查时发起请求，不做定时轮询。
 */
class VersionChecker : public QObject
{
    Q_OBJECT
public:
    explicit VersionChecker(QObject* parent = nullptr);

    /** 当前程序版本，来自编译期注入的 APP_VERSION 宏 */
    static QString currentVersion();

    /** 发起检查；已在进行中时忽略重复请求 */
    void checkLatest();

Q_SIGNALS:
    /** 检查成功；hasUpdate 表示远端版本是否更新 */
    void sigChecked(bool hasUpdate, const QString& latestVersion, const QString& releaseUrl,
                    const QString& notes);
    /** 检查失败，reason 为可展示的原因 */
    void sigFailed(const QString& reason);

private:
    /** 按语义化版本比较：a > b 返回正数，相等 0，小于负数 */
    static int compareVersion(const QString& a, const QString& b);

    QNetworkAccessManager* _nam;
    bool _busy{false};
};

#endif // VERSIONCHECKER_H
