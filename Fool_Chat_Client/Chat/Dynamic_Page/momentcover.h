#ifndef MOMENTCOVER_H
#define MOMENTCOVER_H
/******************************************************************************
*
* @file       momentcover.h
* @brief      动态页顶部封面区 —— 封面图 + 渐变压暗 + 头像/昵称/签名
*
* 封面图优先级：本地自定义(bin/covers/<uid>.jpg) > 内置默认图。
* 点击右侧「换封面」把选中的图复制到 bin/covers/<uid>.jpg，不依赖服务端。
*
******************************************************************************/
#include <QWidget>

class ElaImageCard;
class ElaText;
class QPushButton;

class MomentCover : public QWidget
{
    Q_OBJECT

public:
    explicit MomentCover(QWidget *parent = nullptr);
    ~MomentCover();

    // 设置归属用户，并载入其封面
    void SetUser(int uid, const QString& nick, const QString& signature, const QString& iconPath);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    // 封面图：本地自定义优先，否则内置默认图
    static QString coverFileOf(int uid);
    static QString defaultCoverPath();
    // 载入封面（重新解码并缓存）
    void reloadCover();
    // 弹出选图对话框，成功后覆盖本地封面
    void pickCover();

    ElaImageCard* _avatar{nullptr};   // 头像
    ElaText* _name{nullptr};          // 昵称
    ElaText* _signature{nullptr};     // 签名
    QPushButton* _coverBtn{nullptr};    // 换封面
    QPushButton* _settingBtn{nullptr};  // 设置（占位，暂未接功能）

    QPixmap _cover;                   // 当前封面（已缓存，避免每帧解码）
    int _uid{-1};                     // 归属用户
};

#endif // MOMENTCOVER_H
