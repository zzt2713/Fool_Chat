#include "musicpage.h"
#include "Logger.h"
#include "localdb.h"
#include "apppaths.h"
#include "uitokens.h"
#include <QFileDialog>
#include <QFileInfo>
#include <QDir>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QFrame>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QShowEvent>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

#include <QMediaMetaData>
#include <QUrl>

// Ela组件
#include "ElaIcon.h"
#include "ElaIconButton.h"
#include "ElaPushButton.h"
#include "ElaSlider.h"
#include "ElaTableView.h"
#include "ElaText.h"

namespace {

/**
 * 页面背景：完全透明
 *
 * 主窗口在壁纸模式下靠窗口图透上来，页面自己画任何底色都会把壁纸盖住。
 * 玻璃卡片的观感只来自卡片自身的半透明，不依赖页面背景。
 */
class MusicBackdrop : public QWidget
{
public:
    explicit MusicBackdrop(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_StyledBackground, false);
        setAutoFillBackground(false);
        setStyleSheet(QStringLiteral("background: transparent;"));
    }
};

/** 裁成圆角，尺寸固定，供列表和播放卡复用 */
QPixmap roundedPixmap(const QPixmap& source, int size, qreal radiusRatio)
{
    if (source.isNull() || size <= 0) {
        return QPixmap();
    }

    QPixmap scaled = source.scaled(size, size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    QPixmap result(size, size);
    result.fill(Qt::transparent);

    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QPainterPath path;
    path.addRoundedRect(QRectF(0, 0, size, size), size * radiusRatio, size * radiusRatio);
    painter.setClipPath(path);

    const qreal x = (size - scaled.width()) / 2.0;
    const qreal y = (size - scaled.height()) / 2.0;
    painter.drawPixmap(QPointF(x, y), scaled);
    return result;
}

/**
 * 从已加载的元数据里取封面
 *
 * m4a 里的封面是 attached picture 视频流，FFmpeg 后端放进 ThumbnailImage，
 * 标准 CoverArtImage 一直是空的，所以两者都试。
 */
QPixmap coverFromMetaData(const QMediaMetaData& meta, int size, qreal radiusRatio)
{
    const QVariant candidates[] = {
        meta.value(QMediaMetaData::ThumbnailImage),
        meta.value(QMediaMetaData::CoverArtImage),
    };
    for (const QVariant& candidate : candidates) {
        if (!candidate.canConvert<QImage>()) {
            continue;
        }
        const QImage image = candidate.value<QImage>();
        if (!image.isNull()) {
            return roundedPixmap(QPixmap::fromImage(image), size, radiusRatio);
        }
    }
    return QPixmap();
}

/**
 * 歌单行绘制
 *
 * ElaTableViewStyle 在 SelectRows 下只画悬停底，选中态靠 Qt 默认的虚线焦点框，
 * 在透明背景上非常突兀。这里自己画：圆角淡底 + 左侧封面/图标，不画焦点框。
 */
class SongRowDelegate : public QStyledItemDelegate
{
public:
    explicit SongRowDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const QRect rowRect = option.rect;
        const bool selected = (option.state & QStyle::State_Selected) != 0;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;

        if (selected || hovered) {
            QColor fill = selected ? UITokens->primary() : UITokens->text();
            fill.setAlpha(selected ? 38 : (UITokens->isDark() ? 24 : 18));
            QPainterPath path;
            path.addRoundedRect(QRectF(rowRect).adjusted(0, 2, 0, -2), 7, 7);
            painter->fillPath(path, fill);
        }

        // 第 0 列左侧画音符图标：列表不读文件封面，避免填充歌单时的同步 IO
        int textLeft = rowRect.left() + 8;
        if (index.column() == 0) {
            const int iconSize = 18;
            const QRect iconRect(rowRect.left() + 10,
                                 rowRect.center().y() - iconSize / 2 + 1,
                                 iconSize, iconSize);
            const QColor iconColor = selected ? UITokens->primary() : UITokens->textMuted();
            const QIcon icon = ElaIcon::getInstance()->getElaIcon(ElaIconType::Music, iconColor);
            icon.paint(painter, iconRect, Qt::AlignCenter);
            textLeft = iconRect.right() + 12;
        }

        const int textRight = rowRect.right() - 10;
        const QRect textRect(textLeft, rowRect.top(), qMax(0, textRight - textLeft), rowRect.height());

        QColor color = UITokens->text();
        if (selected) {
            color = UITokens->primary();
        } else if (index.column() > 0) {
            color = UITokens->textSecondary();
        }

        painter->setPen(color);
        QFont font = option.font;
        font.setPixelSize(index.column() == 0 ? 13 : 12);
        painter->setFont(font);

        const Qt::Alignment align = (index.column() == 2)
                                        ? (Qt::AlignRight | Qt::AlignVCenter)
                                        : (Qt::AlignLeft | Qt::AlignVCenter);
        const QString text = index.data(Qt::DisplayRole).toString();
        const QString elided = painter->fontMetrics().elidedText(text, Qt::ElideRight, textRect.width());
        painter->drawText(textRect, align, elided);

        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        Q_UNUSED(index);
        return QSize(option.rect.width(), 44);
    }
};

} // namespace

MusicPage::MusicPage(QWidget *parent) : Page_Base(parent)
{
    setupUI();
    initDatabase();
    initPlayer();
    loadSongsFromDatabase();
}

MusicPage::~MusicPage()
{
}

void MusicPage::initPlayer()
{
    m_player = new QMediaPlayer(this);
    m_audioOutput = new QAudioOutput(this);
    m_player->setAudioOutput(m_audioOutput);
    m_audioOutput->setVolume(0.5);

    connect(m_player, &QMediaPlayer::positionChanged, this, &MusicPage::updatePosition);
    connect(m_player, &QMediaPlayer::durationChanged, this, &MusicPage::updateDuration);

    connect(m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (status == QMediaPlayer::EndOfMedia) {
            playNext();
            return;
        }
        // 元数据就绪后补封面，把读盘从点击栈里挪到播放器的异步加载完成之后
        if (status == QMediaPlayer::LoadedMedia || status == QMediaPlayer::BufferedMedia) {
            applyCoverFromPlayer();
        }
    });
}

void MusicPage::setupUI()
{
    setWindowTitle("音乐盒");

    auto* backdrop = new MusicBackdrop();
    backdrop->setWindowTitle("音乐盒");

    auto* rootLayout = new QHBoxLayout(backdrop);
    rootLayout->setContentsMargins(20, 20, 20, 20);
    rootLayout->setSpacing(20);

    // 左侧播放卡 330 宽，右侧歌单自适应
    rootLayout->addWidget(setupPlayerCard(backdrop), 0);
    rootLayout->addWidget(setupSongList(backdrop), 1);

    addCentralWidget(backdrop, true, false, 0);
    makeContentTransparent();
}

QWidget* MusicPage::setupPlayerCard(QWidget* parent)
{
    auto* card = new QWidget(parent);
    card->setObjectName(QStringLiteral("musicPlayerCard"));
    card->setFixedWidth(330);

    // 卡片底色只做很轻的提亮，壁纸要能透出来；描边负责勾勒轮廓
    const bool dark = UITokens->isDark();
    const QString cardBg = dark ? QStringLiteral("rgba(255,255,255,0.06)")
                                : QStringLiteral("rgba(255,255,255,0.28)");
    const QString cardBorder = dark ? QStringLiteral("rgba(255,255,255,0.14)")
                                    : QStringLiteral("rgba(255,255,255,0.55)");
    card->setStyleSheet(QStringLiteral(
                            "QWidget#musicPlayerCard {"
                            "  background: %1;"
                            "  border: 1px solid %2;"
                            "  border-radius: 16px;"
                            "}")
                            .arg(cardBg, cardBorder));
    card->setAttribute(Qt::WA_StyledBackground, true);

    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(22, 22, 22, 22);
    layout->setSpacing(0);

    m_pCoverLabel = new QLabel(card);
    m_pCoverLabel->setFixedSize(148, 148);
    m_pCoverLabel->setScaledContents(false);
    m_pCoverLabel->setAlignment(Qt::AlignCenter);
    m_pCoverLabel->setStyleSheet(QStringLiteral("background: transparent;"));
    layout->addWidget(m_pCoverLabel, 0, Qt::AlignHCenter);

    m_pCurrentSongLabel = new ElaText(QStringLiteral("未播放"), card);
    m_pCurrentSongLabel->setTextPixelSize(15);
    m_pCurrentSongLabel->setStyleSheet(QStringLiteral("font-weight: 600; background: transparent;"));
    m_pCurrentSongLabel->setAlignment(Qt::AlignCenter);
    layout->addSpacing(16);
    layout->addWidget(m_pCurrentSongLabel);

    m_pCurrentArtistLabel = new ElaText(QStringLiteral("选择一首歌开始"), card);
    m_pCurrentArtistLabel->setTextPixelSize(12);
    m_pCurrentArtistLabel->setStyleSheet(
        QStringLiteral("color: %1; background: transparent;").arg(UiTokens::qss(UITokens->textSecondary())));
    m_pCurrentArtistLabel->setAlignment(Qt::AlignCenter);
    layout->addSpacing(4);
    layout->addWidget(m_pCurrentArtistLabel);

    // ---- 播放控制 ----
    auto* controls = new QWidget(card);
    controls->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* ctrlLayout = new QHBoxLayout(controls);
    ctrlLayout->setContentsMargins(0, 0, 0, 0);
    ctrlLayout->setSpacing(16);
    ctrlLayout->addStretch();

    auto* btnPrev = new ElaIconButton(ElaIconType::BackwardStep, 15, card);
    btnPrev->setFixedSize(34, 34);
    connect(btnPrev, &ElaIconButton::clicked, this, &MusicPage::playPrev);

    m_pPlayBtn = new ElaIconButton(ElaIconType::Play, 16, card);
    m_pPlayBtn->setFixedSize(44, 44);
    m_pPlayBtn->setBorderRadius(22);
    m_pPlayBtn->setStyleSheet(QStringLiteral("background-color: %1;").arg(UiTokens::qss(UITokens->primary())));
    connect(m_pPlayBtn, &ElaIconButton::clicked, this, &MusicPage::togglePlayState);

    auto* btnNext = new ElaIconButton(ElaIconType::ForwardStep, 15, card);
    btnNext->setFixedSize(34, 34);
    connect(btnNext, &ElaIconButton::clicked, this, &MusicPage::playNext);

    ctrlLayout->addWidget(btnPrev);
    ctrlLayout->addWidget(m_pPlayBtn);
    ctrlLayout->addWidget(btnNext);
    ctrlLayout->addStretch();

    layout->addSpacing(18);
    layout->addWidget(controls);

    // ---- 进度 ----
    m_pProgressSlider = new ElaSlider(Qt::Horizontal, card);
    m_pProgressSlider->setRange(0, 100);
    m_pProgressSlider->setValue(0);
    // 拖动时只更新文字，松手才跳转，避免拖动过程中反复 seek 造成卡顿
    connect(m_pProgressSlider, &ElaSlider::sliderMoved, this, [this](int position) {
        m_pTimeNowLabel->setText(formatTime(position));
    });
    connect(m_pProgressSlider, &ElaSlider::sliderReleased, this, [this]() {
        m_player->setPosition(m_pProgressSlider->value());
    });
    // 点击轨道直接跳转
    connect(m_pProgressSlider, &ElaSlider::actionTriggered, this, [this](int action) {
        Q_UNUSED(action);
        if (!m_pProgressSlider->isSliderDown()) {
            m_player->setPosition(m_pProgressSlider->value());
        }
    });
    layout->addSpacing(18);
    layout->addWidget(m_pProgressSlider);

    auto* timeRow = new QWidget(card);
    timeRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* timeLayout = new QHBoxLayout(timeRow);
    timeLayout->setContentsMargins(0, 0, 0, 0);
    m_pTimeNowLabel = new ElaText(QStringLiteral("00:00"), card);
    m_pTimeNowLabel->setTextPixelSize(11);
    m_pTimeNowLabel->setStyleSheet(
        QStringLiteral("color: %1; background: transparent;").arg(UiTokens::qss(UITokens->textMuted())));
    m_pTimeTotalLabel = new ElaText(QStringLiteral("00:00"), card);
    m_pTimeTotalLabel->setTextPixelSize(11);
    m_pTimeTotalLabel->setStyleSheet(
        QStringLiteral("color: %1; background: transparent;").arg(UiTokens::qss(UITokens->textMuted())));
    timeLayout->addWidget(m_pTimeNowLabel);
    timeLayout->addStretch();
    timeLayout->addWidget(m_pTimeTotalLabel);
    layout->addSpacing(6);
    layout->addWidget(timeRow);

    layout->addStretch();

    // ---- 音量 ----
    auto* volumeRow = new QWidget(card);
    volumeRow->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* volumeLayout = new QHBoxLayout(volumeRow);
    volumeLayout->setContentsMargins(0, 0, 0, 0);
    volumeLayout->setSpacing(8);

    auto* btnVolume = new ElaIconButton(ElaIconType::VolumeHigh, 13, card);
    btnVolume->setFixedSize(26, 26);

    m_pVolumeSlider = new ElaSlider(Qt::Horizontal, card);
    m_pVolumeSlider->setRange(0, 100);
    m_pVolumeSlider->setValue(50);

    connect(m_pVolumeSlider, &ElaSlider::valueChanged, this, [this, btnVolume](int value) {
        m_audioOutput->setVolume(value / 100.0);
        if (value == 0) {
            btnVolume->setAwesome(ElaIconType::VolumeXmark);
        } else if (value < 50) {
            btnVolume->setAwesome(ElaIconType::VolumeLow);
        } else {
            btnVolume->setAwesome(ElaIconType::VolumeHigh);
        }
    });

    connect(btnVolume, &ElaIconButton::clicked, this, [this]() {
        if (m_pVolumeSlider->value() > 0) {
            m_value = m_pVolumeSlider->value();
            m_pVolumeSlider->setValue(0);
        } else {
            m_pVolumeSlider->setValue(m_value);
        }
    });

    volumeLayout->addWidget(btnVolume);
    volumeLayout->addWidget(m_pVolumeSlider, 1);
    layout->addWidget(volumeRow);

    return card;
}

QWidget* MusicPage::setupSongList(QWidget* parent)
{
    auto* pane = new QWidget(parent);
    pane->setObjectName(QStringLiteral("musicListPane"));
    pane->setStyleSheet(QStringLiteral("background: transparent;"));
    pane->setAutoFillBackground(false);
    auto* paneLayout = new QVBoxLayout(pane);
    paneLayout->setContentsMargins(0, 0, 0, 0);
    paneLayout->setSpacing(0);

    // ---- 标题行 ----
    auto* head = new QWidget(pane);
    head->setFixedHeight(40);
    head->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* headLayout = new QHBoxLayout(head);
    headLayout->setContentsMargins(8, 0, 8, 0);
    headLayout->setSpacing(10);

    auto* title = new ElaText(QStringLiteral("我的音乐"), head);
    title->setTextPixelSize(14);
    title->setStyleSheet(QStringLiteral("font-weight: 600; background: transparent;"));

    m_pSongCountLabel = new ElaText(QStringLiteral("0 首"), head);
    m_pSongCountLabel->setTextPixelSize(11);
    m_pSongCountLabel->setStyleSheet(
        QStringLiteral("color: %1; background: transparent;").arg(UiTokens::qss(UITokens->textMuted())));

    headLayout->addWidget(title);
    headLayout->addWidget(m_pSongCountLabel);
    headLayout->addStretch();

    auto* btnAdd = new ElaPushButton(QStringLiteral("＋ 添加"), head);
    btnAdd->setFixedHeight(28);
    btnAdd->setMinimumWidth(74);
    connect(btnAdd, &ElaPushButton::clicked, this, &MusicPage::onAddSong);

    auto* btnDelete = new ElaPushButton(QStringLiteral("删除"), head);
    btnDelete->setFixedHeight(28);
    btnDelete->setMinimumWidth(56);
    connect(btnDelete, &ElaPushButton::clicked, this, &MusicPage::onDeleteSong);

    headLayout->addWidget(btnAdd);
    headLayout->addWidget(btnDelete);

    paneLayout->addWidget(head);

    // ---- 歌单 ----
    m_pSongTable = new ElaTableView(pane);
    m_pTableModel = new QStandardItemModel(this);
    m_pTableModel->setHorizontalHeaderLabels(
        QStringList() << QStringLiteral("歌曲名称") << QStringLiteral("歌手") << QStringLiteral("时长"));
    m_pSongTable->setModel(m_pTableModel);

    m_pSongTable->horizontalHeader()->setVisible(false);
    m_pSongTable->verticalHeader()->setVisible(false);
    m_pSongTable->verticalHeader()->setDefaultSectionSize(44);
    m_pSongTable->setShowGrid(false);
    m_pSongTable->setAlternatingRowColors(false);
    m_pSongTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pSongTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pSongTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    // 自绘选中底，不要 Qt 的虚线焦点框
    m_pSongTable->setFocusPolicy(Qt::NoFocus);
    m_pSongTable->setContextMenuPolicy(Qt::CustomContextMenu);
    m_pSongTable->setIconSize(QSize(24, 24));
    m_pSongTable->setFrameShape(QFrame::NoFrame);
    m_pSongTable->setItemDelegate(new SongRowDelegate(m_pSongTable));
    // 视口和表格本体都要透明，否则壁纸模式下会出现一块实色板
    m_pSongTable->setStyleSheet(QStringLiteral(
        "QTableView { background: transparent; border: none; }"
        "QTableView::item { border: none; background: transparent; }"
        "QHeaderView { background: transparent; border: none; }"));
    m_pSongTable->viewport()->setAutoFillBackground(false);
    m_pSongTable->viewport()->setAttribute(Qt::WA_StyledBackground, false);

    m_pSongTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_pSongTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    m_pSongTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Fixed);
    m_pSongTable->setColumnWidth(1, 120);
    m_pSongTable->setColumnWidth(2, 56);

    connect(m_pSongTable, &ElaTableView::clicked, this, [this](const QModelIndex &index) {
        playMusic(index.row());
    });
    connect(m_pSongTable, &ElaTableView::customContextMenuRequested, this, &MusicPage::onContextMenu);

    paneLayout->addWidget(m_pSongTable, 1);

    return pane;
}

void MusicPage::onAddSong()
{
    QStringList fileNames = QFileDialog::getOpenFileNames(
        this, QStringLiteral("选择音乐"), QDir::homePath(),
        QStringLiteral("音频文件 (*.mp3 *.flac *.wav *.m4a)"));

    if (fileNames.isEmpty()) {
        return;
    }

    QSqlDatabase db = LocalDB::instance()->database();

    if (!db.isOpen()) {
        db.open();
        if (!db.isOpen()) {
            LOG_ERROR("music db open failed: " + db.lastError().text().toStdString());
            return;
        }
    }

    QSqlQuery query(db);
    db.transaction();

    for (const QString &filePath : fileNames) {
        QFileInfo fileInfo(filePath);
        QString title = fileInfo.baseName();
        QString artist = QStringLiteral("***");
        QString album = QStringLiteral("本地音乐");
        QString duration = QStringLiteral("--:--");

        query.prepare(QStringLiteral("INSERT INTO songs (file_path, title, artist, album, duration) "
                                     "VALUES (:path, :title, :artist, :album, :duration)"));
        query.bindValue(":path", filePath);
        query.bindValue(":title", title);
        query.bindValue(":artist", artist);
        query.bindValue(":album", album);
        query.bindValue(":duration", duration);

        if (query.exec()) {
            int newId = query.lastInsertId().toInt();
            addRowToTable(newId, title, artist, album, duration, filePath);
        }
    }
    db.commit();

    m_pSongCountLabel->setText(QStringLiteral("%1 首").arg(m_pTableModel->rowCount()));
}

void MusicPage::playMusic(int row)
{
    if (row < 0 || row >= m_pTableModel->rowCount()) {
        return;
    }

    QString filePath = m_pTableModel->item(row, 0)->data(Qt::UserRole + 1).toString();
    QString title = m_pTableModel->item(row, 0)->text();
    QString artist = m_pTableModel->item(row, 1)->text();

    m_player->setSource(QUrl::fromLocalFile(filePath));
    m_player->play();

    m_currentRow = row;
    refreshNowPlaying(title, artist, filePath);
    m_pPlayBtn->setAwesome(ElaIconType::CirclePause);
    m_pPlayBtn->update();
}

void MusicPage::refreshNowPlaying(const QString& title, const QString& artist, const QString& filePath)
{
    m_pCurrentSongLabel->setText(title.isEmpty() ? QStringLiteral("未播放") : title);
    m_pCurrentArtistLabel->setText(artist.isEmpty() ? QStringLiteral("未知歌手") : artist);
    m_pendingCoverPath = filePath;

    // 元数据要等播放器把文件读进 LoadedMedia 才可用，切歌瞬间取不到。
    // 这里先清空，等 mediaStatusChanged 再补图，避免在点击栈里同步建播放器读盘。
    m_pCoverLabel->clear();

    if (filePath.isEmpty()) {
        return;
    }
    applyCoverFromPlayer();
}

void MusicPage::applyCoverFromPlayer()
{
    if (m_pendingCoverPath.isEmpty() || m_player == nullptr) {
        return;
    }
    const QPixmap cover = coverFromMetaData(m_player->metaData(), 148, 0.08);
    if (!cover.isNull()) {
        m_pCoverLabel->setPixmap(cover);
        m_pendingCoverPath.clear();
    }
}

void MusicPage::togglePlayState()
{
    if (m_player->playbackState() == QMediaPlayer::PlayingState) {
        m_player->pause();
        m_pPlayBtn->setAwesome(ElaIconType::Play);
    } else {
        if (m_player->source().isEmpty() && m_pTableModel->rowCount() > 0) {
            playMusic(0);
        } else {
            m_player->play();
            m_pPlayBtn->setAwesome(ElaIconType::CirclePause);
        }
    }
    m_pPlayBtn->update();
}

void MusicPage::playNext()
{
    if (m_pTableModel->rowCount() <= 0) {
        return;
    }
    int nextRow = m_currentRow + 1;
    if (nextRow >= m_pTableModel->rowCount()) {
        nextRow = 0;
    }
    playMusic(nextRow);
}

void MusicPage::playPrev()
{
    if (m_pTableModel->rowCount() <= 0) {
        return;
    }
    int prevRow = m_currentRow - 1;
    if (prevRow < 0) {
        prevRow = m_pTableModel->rowCount() - 1;
    }
    playMusic(prevRow);
}

void MusicPage::updateDuration(qint64 duration)
{
    m_pProgressSlider->setRange(0, static_cast<int>(duration));
    m_pTimeTotalLabel->setText(formatTime(duration));
}

void MusicPage::updatePosition(qint64 position)
{
    if (!m_pProgressSlider->isSliderDown()) {
        m_pProgressSlider->setValue(static_cast<int>(position));
    }
    m_pTimeNowLabel->setText(formatTime(position));
}

QString MusicPage::formatTime(qint64 ms)
{
    int seconds = static_cast<int>((ms / 1000) % 60);
    int minutes = static_cast<int>((ms / 60000) % 60);
    return QStringLiteral("%1:%2").arg(minutes, 2, 10, QChar('0')).arg(seconds, 2, 10, QChar('0'));
}

void MusicPage::onDeleteSong()
{
    int row = m_pSongTable->currentIndex().row();
    if (row < 0 || row >= m_pTableModel->rowCount()) {
        return;
    }

    int dbId = m_pTableModel->item(row, 0)->data(Qt::UserRole).toInt();

    QSqlDatabase db = LocalDB::instance()->database();
    QSqlQuery query(db);
    query.prepare(QStringLiteral("DELETE FROM songs WHERE id = :id"));
    query.bindValue(":id", dbId);
    query.exec();

    m_pTableModel->removeRow(row);
    m_pSongCountLabel->setText(QStringLiteral("%1 首").arg(m_pTableModel->rowCount()));

    if (m_currentRow == row) {
        m_currentRow = -1;
        m_player->stop();
        refreshNowPlaying(QString(), QString(), QString());
        m_pPlayBtn->setAwesome(ElaIconType::Play);
        m_pPlayBtn->update();
    } else if (m_currentRow > row) {
        --m_currentRow;
    }
}

void MusicPage::onContextMenu(const QPoint& pos)
{
    QModelIndex index = m_pSongTable->indexAt(pos);
    if (!index.isValid()) {
        return;
    }

    QMenu menu(this);
    QAction* deleteAction = menu.addAction(QStringLiteral("删除"));

    connect(deleteAction, &QAction::triggered, this, [this, index]() {
        int row = index.row();
        if (row < 0 || row >= m_pTableModel->rowCount()) {
            return;
        }
        int dbId = m_pTableModel->item(row, 0)->data(Qt::UserRole).toInt();

        QSqlDatabase db = LocalDB::instance()->database();
        QSqlQuery query(db);
        query.prepare(QStringLiteral("DELETE FROM songs WHERE id = :id"));
        query.bindValue(":id", dbId);
        query.exec();

        m_pTableModel->removeRow(row);
        m_pSongCountLabel->setText(QStringLiteral("%1 首").arg(m_pTableModel->rowCount()));
    });

    menu.exec(m_pSongTable->viewport()->mapToGlobal(pos));
}

void MusicPage::addRowToTable(int id, QString title, QString artist, QString album, QString duration, QString filePath)
{
    Q_UNUSED(album);

    auto* songItem = new QStandardItem(title);
    songItem->setData(id, Qt::UserRole);
    songItem->setData(filePath, Qt::UserRole + 1);

    auto* artistItem = new QStandardItem(artist);
    auto* durationItem = new QStandardItem(duration);

    m_pTableModel->appendRow(QList<QStandardItem*>() << songItem << artistItem << durationItem);
}

void MusicPage::showEvent(QShowEvent* event)
{
    Page_Base::showEvent(event);
    // 查询挪出 show 事件本身：先完成本帧绘制再刷新列表，避免 IO 卡首帧
    QTimer::singleShot(0, this, &MusicPage::loadSongsFromDatabase);
}

void MusicPage::loadSongsFromDatabase()
{
    // 重入安全：先清后填（进页刷新与清理缓存后重载共用）
    m_pTableModel->removeRows(0, m_pTableModel->rowCount());

    QSqlDatabase db = LocalDB::instance()->database();
    QSqlQuery query(QStringLiteral("SELECT id, title, artist, album, duration, file_path FROM songs"), db);
    while (query.next()) {
        int id = query.value(0).toInt();
        QString title = query.value(1).toString();
        QString artist = query.value(2).toString();
        QString album = query.value(3).toString();
        QString duration = query.value(4).toString();
        QString path = query.value(5).toString();

        addRowToTable(id, title, artist, album, duration, path);
    }

    m_pSongCountLabel->setText(QStringLiteral("%1 首").arg(m_pTableModel->rowCount()));
}

void MusicPage::initDatabase()
{
    // 统一走 LocalDB：库文件、连接名、建表都在那里管理
    if (!LocalDB::instance()->open()) {
        LOG_ERROR("music db init failed: "
                  + LocalDB::instance()->lastError().toStdString());
    }
}
