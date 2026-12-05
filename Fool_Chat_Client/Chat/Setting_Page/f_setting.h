#ifndef F_SETTING_H
#define F_SETTING_H

#include "ranimg.h"
#include "ElaScrollPage.h"
#include "ElaWindow.h"
#include <QButtonGroup>
#include <QMap>
#include <QPixmap>
#include <QRadioButton>
#include <QVariant>

class QListWidget;
class QListWidgetItem;
class QStackedWidget;
/******************************************************************************
*
* @file       f_setting.h
* @brief      设置页 Function
*
* @author     Fool
* @date       2026/03/03
* @history
*****************************************************************************/

class ElaRadioButton;
class ElaToggleSwitch;
class ElaComboBox;
class ElaToolButton;
class ElaPushButton;
class QVBoxLayout;
class F_Setting : public ElaScrollPage
{
public:
    F_Setting(QWidget* parent);
    ~F_Setting();

private:
    // 界面偏好持久化到 ui_settings.ini（主题/窗口效果/导航/切换效果/用户卡片等）
    void saveUiSettings(const QString& key, const QVariant& value);
    /** 应用目录更改（changeKind 1=数据 2=插件），migrate 为是否复制现有内容 */
    void applyPathChange(int changeKind, const QString& target, bool migrate);

    // 按透明度重新混合两套主题壁纸并交给窗口；拖动结束才调用，避免频繁重绘
    void applyWallpaperAlpha(int value);
    /** 整窗不透明度（50-100），作用于主窗口整体 */
    void applyWindowOpacity(int value);
    // 首次使用时从磁盘加载两套壁纸原图，之后复用内存副本
    void ensureWallpaperCache();
    QPixmap _lightWallpaperCache;
    QPixmap _darkWallpaperCache;
    bool _wallpaperCacheLoaded{false};

    // ——— 随机壁纸源 ———
    /** 构建「壁纸来源」行：提供商单选由插件动态决定 */
    QWidget* buildImageSourceRow();
    /** 按当前生效的壁纸源插件重建该行；无可用提供商时整行隐藏 */
    void rebuildImageSourceRow();

    QWidget* _imageSourceHost{nullptr};
    QWidget* _shortcutHost{nullptr};   // 快捷键配置区容器
    QList<QWidget*> _devModeTargets;   // 随开发者模式开关显隐的区块
    QList<QWidget*> _shortcutBinders;  // 便于恢复默认后刷新显示
    bool _rebuildingSourceRow{false};   // 防重入
    QVBoxLayout* _imageSourceHostLayout{nullptr};
    /** 弹出某个提供商下的分类选择浮层，provider 为 LoliAPI / Alcy / uapis */
    void showCategoryPopup(const QString& provider);
    /** 按当前选中的图源拉一张新壁纸并替换 */
    void fetchWallpaperFromSource(const QString& sourceId, QWidget* feedbackHost);
    /** 持久化图源选择 */
    void saveImageSource(const QString& sourceId);
    /** 读取上次选择的图源 id */
    static QString loadImageSource();
    /** 刷新按钮进入/退出「刷新中」状态 */
    void setRefreshBusy(bool busy);

    // 提供商名 → 单选按钮，内置与插件源统一存这里
    QMap<QString, ElaRadioButton*> _providerRadios;
    QButtonGroup* _sourceGroup{nullptr};
    // 构造时缓存主窗口指针：ElaScrollPage 内部可能重设 parent，事后 parent() 取不到 ElaWindow
    ElaWindow* _hostWindow{nullptr};
    ElaPushButton* _refreshButton{nullptr};
    QString _uapisCategoryId;   // uapis 下当前选中的具体分类
    QString _alcyCategoryId;    // Alcy 下当前选中的具体分类

private:
    ElaComboBox* _themeComboBox{nullptr};
    ElaComboBox* _themeStyleComboBox{nullptr};   // 主题样式：只列已启用的主题插件
    ElaComboBox* _bubbleStyleComboBox{nullptr};  // 气泡样式：只列已启用的 bubble-style 插件
    QListWidget* _sectionList{nullptr};          // 左侧分类导航
    QStackedWidget* _sectionStack{nullptr};      // 右侧分类内容栈
    bool _shortcutSectionVisible{false};         // 构造时快捷键分类是否已建
    ElaComboBox* _otherComboBox{nullptr};
    ElaRadioButton* _normalButton{nullptr};

    ElaRadioButton* _windowNormalButton{nullptr};
    ElaRadioButton* _windowPixmapButton{nullptr};
    ElaRadioButton* _windowMovieButton{nullptr};

    ElaRadioButton* _elaMicaButton{nullptr};
#ifdef Q_OS_WIN
    ElaRadioButton* _micaButton{nullptr};
    ElaRadioButton* _micaAltButton{nullptr};
    ElaRadioButton* _acrylicButton{nullptr};
    ElaRadioButton* _dwmBlurnormalButton{nullptr};
#endif
    ElaToggleSwitch* _userCardSwitchButton{nullptr};
    ElaRadioButton* _minimumButton{nullptr};
    ElaRadioButton* _compactButton{nullptr};
    ElaRadioButton* _maximumButton{nullptr};
    ElaRadioButton* _autoButton{nullptr};

    ElaRadioButton* _noneButton{nullptr};
    ElaRadioButton* _popupButton{nullptr};
    ElaRadioButton* _scaleButton{nullptr};
    ElaRadioButton* _flipButton{nullptr};
    ElaRadioButton* _blurButton{nullptr};

};

#endif // F_SETTING_H
