#ifndef MUSICPAGE_H
#define MUSICPAGE_H
/******************************************************************************
*
* @file       musicpage.h
* @brief      音乐页 Function
*
* @author     Fool
* @date       2026/03/08
* @history
*****************************************************************************/
#include "../Chat_Comp/page_base.h"
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QMediaPlayer>
#include <QAudioOutput>
#include "ElaSlider.h"

class ElaTableView;
class ElaText;
class ElaSlider;
class ElaIconButton;
class QStandardItemModel;
class QLabel;

class MusicPage : public Page_Base
{
    Q_OBJECT

public:
    Q_INVOKABLE explicit MusicPage(QWidget *parent = nullptr);
    ~MusicPage();

protected:
    // 进页时重载歌单（配合设置页"清理缓存"即时生效）
    void showEvent(QShowEvent* event) override;

private:
    void setupUI();
    QWidget* setupPlayerCard(QWidget* parent);
    QWidget* setupSongList(QWidget* parent);

    void initDatabase();
    void loadSongsFromDatabase();
    void addRowToTable(int id, QString title, QString artist, QString album, QString duration, QString filePath);

    // 播放器
    void initPlayer();              // 初始化播放器
    void playMusic(int row);        // 播放指定行的音乐
    void togglePlayState();         // 切换 播放/暂停
    void playNext();                // 下一首
    void playPrev();                // 上一首
    void updateDuration(qint64 duration); // 更新总时长
    void updatePosition(qint64 position); // 更新进度
    // 刷新播放卡片：文字 + 从文件读内嵌封面
    void refreshNowPlaying(const QString& title, const QString& artist, const QString& filePath);
    // 播放器元数据就绪后补封面
    void applyCoverFromPlayer();
    QString formatTime(qint64 ms);

    // 控件指针
    ElaText* m_pCurrentSongLabel{nullptr};
    ElaText* m_pCurrentArtistLabel{nullptr};
    ElaText* m_pSongCountLabel{nullptr};
    ElaText* m_pTimeNowLabel{nullptr};
    ElaText* m_pTimeTotalLabel{nullptr};
    QLabel* m_pCoverLabel{nullptr};
    ElaIconButton* m_pPlayBtn{nullptr};
    ElaSlider* m_pProgressSlider{nullptr};
    ElaSlider* m_pVolumeSlider{nullptr};

    // 数据模型
    QStandardItemModel* m_pTableModel{nullptr};
    ElaTableView* m_pSongTable{nullptr};

    // 核心对象
    QMediaPlayer* m_player{nullptr};
    QAudioOutput* m_audioOutput{nullptr};
    int m_currentRow = -1;
    int m_value = 50;   // 静音前音量
    QString m_pendingCoverPath;  // 等待元数据加载完成后取封面的文件路径

private slots:
    void onAddSong();
    void onDeleteSong();
    void onContextMenu(const QPoint& pos);
};

#endif // MUSICPAGE_H
