#include "tooluicard.h"

#include "ElaTheme.h"
#include "uitokens.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QSizePolicy>
#include <QVBoxLayout>

namespace {

constexpr int kCardRadius = 14;
constexpr int kPadX = 14;
constexpr int kPadY = 12;
constexpr int kCardMinWidth = 250;

// 表盘：静态指针，角度由工具的时分秒换算
class DialWidget : public QWidget
{
public:
    DialWidget(int hour, int minute, int second, QWidget* parent)
        : QWidget(parent)
        , _hour(hour)
        , _minute(minute)
        , _second(second)
    {
        setFixedSize(58, 58);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QPointF c(width() / 2.0, height() / 2.0);
        p.setPen(QPen(UITokens->border(), 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(rect().adjusted(1, 1, -1, -1));

        auto hand = [&](qreal angleDeg, qreal length, qreal w, const QColor& color) {
            p.save();
            p.translate(c);
            p.rotate(angleDeg);
            p.setPen(QPen(color, w, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(0, 0), QPointF(0, -length));
            p.restore();
        };
        hand((_hour % 12) * 30.0 + _minute * 0.5, 13, 2.0, UITokens->text());
        hand(_minute * 6.0, 19, 2.0, UITokens->text());
        if (_second >= 0) {
            hand(_second * 6.0, 22, 1.0, UITokens->primary());
        }
        p.setPen(Qt::NoPen);
        p.setBrush(UITokens->primary());
        p.drawEllipse(c, 2.5, 2.5);
    }

private:
    int _hour;
    int _minute;
    int _second;
};

// 角色 → 颜色。每次 applyTheme 重新取，跟随主题与主题插件
QColor roleColor(const QString& role)
{
    if (role == QLatin1String("secondary")) {
        return UITokens->textSecondary();
    }
    if (role == QLatin1String("muted")) {
        return UITokens->textMuted();
    }
    if (role == QLatin1String("primary")) {
        return UITokens->primary();
    }
    if (role == QLatin1String("success")) {
        return UITokens->success();
    }
    if (role == QLatin1String("danger")) {
        return UITokens->danger();
    }
    return UITokens->text();
}

// 语义色：成功/警告/危险，与通知等级色保持一致（这两个是有意写死的语义色）
QColor levelColor(const QString& level)
{
    if (level == QLatin1String("warning")) {
        return QColor(0xE6, 0xA2, 0x3C);
    }
    if (level == QLatin1String("success")) {
        return QColor(0x67, 0xC2, 0x3A);
    }
    if (level == QLatin1String("danger") || level == QLatin1String("error")) {
        return UITokens->danger();
    }
    return QColor(0x40, 0x9E, 0xFF);
}

QString dataString(const QJsonObject& data, const char* key)
{
    return data.value(QLatin1String(key)).toString();
}

QJsonArray dataArray(const QJsonObject& data, const char* key)
{
    return data.value(QLatin1String(key)).toArray();
}

} // namespace

ToolUiCard::ToolUiCard(QWidget* parent)
    : QWidget(parent)
{
    _root = new QVBoxLayout(this);
    _root->setContentsMargins(kPadX, kPadY, kPadX, kPadY);
    _root->setSpacing(0);
    // 圆角外要透明，否则壁纸上会露出一块方形底；背景全部由 paintEvent 自绘
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAutoFillBackground(false);
    // 只定下限：内容短时卡片自己收缩，超长文案由换行解决，不需要硬上限
    setMinimumWidth(kCardMinWidth);
    // 高度随内容走：卡片里的区块高度差别很大，固定高度会裁字
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Minimum);
    connect(UiTokens::instance(), &UiTokens::sigThemeChanged, this, &ToolUiCard::applyTheme);
}

ToolUiCard* ToolUiCard::create(const QJsonArray& uis, QWidget* parent)
{
    auto* card = new ToolUiCard(parent);
    card->buildFrom(uis);
    return card;
}

void ToolUiCard::buildFrom(const QJsonArray& uis)
{
    // 一次调用可能声明多个回执（如同时查好友和通知），卡片只展示最后一个：
    // 堆叠会让气泡长成一张报表
    const QJsonObject ui = uis.last().toObject();
    const QString kind = ui.value(QLatin1String("kind")).toString();
    const QJsonObject data = ui.value(QLatin1String("data")).toObject();

    if (kind == QLatin1String("clock")) {
        _root->addWidget(buildClock(data));
    }
    else if (kind == QLatin1String("contacts")) {
        _root->addWidget(buildContacts(data));
    }
    else if (kind == QLatin1String("notices")) {
        _root->addWidget(buildNotices(data));
    }
    else {
        _root->addWidget(buildReceipt(data));
    }
    applyTheme();
}

QLabel* ToolUiCard::makeLabel(const QString& text, const QString& role, int pixelSize, bool bold)
{
    auto* label = new QLabel(text, this);
    label->setWordWrap(false);
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    label->setProperty("uiRole", role);
    QFont f(QStringLiteral("Microsoft YaHei"));
    f.setPixelSize(pixelSize);
    f.setBold(bold);
    label->setFont(f);
    label->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(roleColor(role))));
    _labels.append(label);
    _fontBases.append({label, pixelSize});
    return label;
}

QString ToolUiCard::chipStyle() const
{
    return QStringLiteral("color: %1; background: %2; border: 1px solid %3;"
                          " border-radius: 6px; padding: 1px 6px;")
        .arg(UiTokens::qss(UITokens->textSecondary()),
             UiTokens::qss(UITokens->surfaceInput()),
             UiTokens::qss(UITokens->divider()));
}

QWidget* ToolUiCard::makeChip(const QString& text, bool mono)
{
    auto* chip = new QLabel(text, this);
    chip->setWordWrap(false);
    chip->setAttribute(Qt::WA_StyledBackground, true);
    chip->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    QFont f(mono ? QStringLiteral("Consolas") : QStringLiteral("Microsoft YaHei"));
    f.setPixelSize(11);
    chip->setFont(f);
    chip->setStyleSheet(chipStyle());
    // chip 同样跟随 Ctrl+滚轮：不登记的话大字号下 chips 明显偏小
    _fontBases.append({chip, 11});
    _chips.append(chip);
    return chip;
}

QWidget* ToolUiCard::buildHeader(const QString& title, const QString& tool, const QString& status)
{
    auto* head = new QWidget(this);
    auto* row = new QHBoxLayout(head);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(7);
    row->addWidget(makeLabel(title, QStringLiteral("secondary"), 11));

    if (!tool.isEmpty()) {
        auto* toolLabel = makeLabel(tool, QStringLiteral("muted"), 10);
        QFont mono(QStringLiteral("Consolas"));
        mono.setPixelSize(10);
        toolLabel->setFont(mono);
        row->addWidget(toolLabel);
    }
    row->addStretch();

    if (!status.isEmpty()) {
        // 状态文案带语义色：在线/实时用成功色，其余用次级色
        const bool positive = status.contains(QStringLiteral("在线"))
                              || status.contains(QStringLiteral("实时"));
        auto* statusLabel = makeLabel(status,
                                      positive ? QStringLiteral("success") : QStringLiteral("muted"),
                                      10);
        row->addWidget(statusLabel);
    }
    return head;
}

QWidget* ToolUiCard::buildClock(const QJsonObject& data)
{
    auto* box = new QWidget(this);
    auto* lay = new QVBoxLayout(box);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    const QString zone = dataString(data, "zone");
    const QString zoneLabel = dataString(data, "zoneLabel");
    lay->addWidget(buildHeader(dataString(data, "title").isEmpty()
                                   ? QStringLiteral("本地时间")
                                   : dataString(data, "title"),
                               dataString(data, "tool"),
                               dataString(data, "status")));

    // 时间行：大号时间 + 秒（小号）+ 右侧表盘
    auto* timeRow = new QWidget(this);
    auto* timeLay = new QHBoxLayout(timeRow);
    timeLay->setContentsMargins(0, 2, 0, 0);
    timeLay->setSpacing(10);

    auto* timeCol = new QVBoxLayout();
    timeCol->setContentsMargins(0, 0, 0, 0);
    timeCol->setSpacing(4);

    auto* clockLine = new QWidget(this);
    auto* clockLay = new QHBoxLayout(clockLine);
    clockLay->setContentsMargins(0, 0, 0, 0);
    clockLay->setSpacing(2);
    const QString hmText = dataString(data, "time");
    auto* hm = makeLabel(hmText.isEmpty() ? QStringLiteral("--:--") : hmText,
                         QStringLiteral("title"), 38);
    QFont hmFont = hm->font();
    hmFont.setWeight(QFont::Light);
    hm->setFont(hmFont);
    clockLay->addWidget(hm, 0, Qt::AlignBottom);
    const QString secText = dataString(data, "seconds");
    if (!secText.isEmpty()) {
        auto* sec = makeLabel(secText, QStringLiteral("secondary"), 15);
        QFont secFont = sec->font();
        secFont.setWeight(QFont::Light);
        sec->setFont(secFont);
        clockLay->addWidget(sec, 0, Qt::AlignBottom);
    }
    clockLay->addStretch();
    timeCol->addWidget(clockLine);

    const QString date = dataString(data, "date");
    if (!date.isEmpty()) {
        timeCol->addWidget(makeLabel(date, QStringLiteral("secondary"), 12));
    }

    auto* chips = new QWidget(this);
    auto* chipLay = new QHBoxLayout(chips);
    chipLay->setContentsMargins(0, 2, 0, 0);
    chipLay->setSpacing(6);
    if (!zone.isEmpty()) {
        chipLay->addWidget(makeChip(zone, true));
    }
    if (!zoneLabel.isEmpty()) {
        chipLay->addWidget(makeChip(zoneLabel, false));
    }
    chipLay->addStretch();
    timeCol->addWidget(chips);

    timeLay->addLayout(timeCol, 1);

    // 表盘：静态指针，角度来自工具给的时分秒
    const int hh = data.value(QLatin1String("hour")).toInt(-1);
    const int mm = data.value(QLatin1String("minute")).toInt(-1);
    const int ss = data.value(QLatin1String("second")).toInt(-1);
    if (hh >= 0 && mm >= 0) {
        auto* dial = new DialWidget(hh, mm, ss, this);
        dial->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        timeLay->addWidget(dial, 0, Qt::AlignVCenter);
    }

    lay->addWidget(timeRow);

    const QString note = dataString(data, "note");
    if (!note.isEmpty()) {
        lay->addWidget(makeLabel(note, QStringLiteral("muted"), 11));
    }
    return box;
}

QWidget* ToolUiCard::buildContacts(const QJsonObject& data)
{
    auto* box = new QWidget(this);
    auto* lay = new QVBoxLayout(box);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    const QJsonArray friends = dataArray(data, "friends");
    const int online = data.value(QLatin1String("online")).toInt();
    const int total = data.value(QLatin1String("total")).toInt(friends.size());

    lay->addWidget(buildHeader(dataString(data, "title").isEmpty()
                                   ? QStringLiteral("通讯录")
                                   : dataString(data, "title"),
                               dataString(data, "tool"),
                               dataString(data, "status")));

    // 数字行
    auto* numRow = new QWidget(this);
    auto* numLay = new QHBoxLayout(numRow);
    numLay->setContentsMargins(0, 0, 0, 0);
    numLay->setSpacing(7);
    auto* num = makeLabel(QString::number(online), QStringLiteral("title"), 26);
    QFont numFont = num->font();
    numFont.setWeight(QFont::Light);
    num->setFont(numFont);
    numLay->addWidget(num, 0, Qt::AlignBottom);
    numLay->addWidget(makeLabel(QStringLiteral("位好友在线 · 共 %1 位").arg(total),
                                QStringLiteral("secondary"),
                                12),
                      0, Qt::AlignBottom);
    numLay->addStretch();
    lay->addWidget(numRow);

    // 头像堆 + 名字 chip（最多 3 个，其余折叠成 +N）
    if (!friends.isEmpty()) {
        auto* stackRow = new QWidget(this);
        auto* stackLay = new QHBoxLayout(stackRow);
        stackLay->setContentsMargins(0, 2, 0, 0);
        stackLay->setSpacing(0);
        const int shown = qMin(3, friends.size());
        const QVector<QColor> colors = {QColor(0x5A, 0xA8, 0xFF), QColor(0x8B, 0x6C, 0xF0),
                                        QColor(0x4F, 0xBF, 0x8B)};
        for (int i = 0; i < shown; ++i) {
            const QJsonObject f = friends.at(i).toObject();
            // 离线好友的头像去饱和，一眼区分
            const bool online = f.value(QLatin1String("online")).toBool(true);
            auto* avatar = new QLabel(this);
            avatar->setFixedSize(28, 28);
            avatar->setAlignment(Qt::AlignCenter);
            const QString name = f.value(QLatin1String("name")).toString();
            avatar->setText(name.left(1));
            QFont af(QStringLiteral("Microsoft YaHei"));
            af.setPixelSize(11);
            af.setBold(true);
            avatar->setFont(af);
            QColor c = online ? colors.at(i % colors.size()) : QColor(0x9A, 0xA4, 0xB2);
            auto paintAvatar = [avatar, c]() {
                avatar->setStyleSheet(QStringLiteral("color: #fff; border-radius: 14px;"
                                                     " border: 2px solid %1; background: %2;")
                                          .arg(UiTokens::qss(UITokens->surfaceRaised()),
                                               c.name()));
            };
            paintAvatar();
            _themeRefreshers.append(paintAvatar);
            _fontBases.append({avatar, 11});
            if (i > 0) {
                stackLay->addSpacing(-8);
            }
            stackLay->addWidget(avatar);
        }
        if (friends.size() > shown) {
            auto* more = new QLabel(QStringLiteral("+%1").arg(friends.size() - shown), this);
            more->setFixedSize(28, 28);
            more->setAlignment(Qt::AlignCenter);
            QFont mf(QStringLiteral("Microsoft YaHei"));
            mf.setPixelSize(10);
            more->setFont(mf);
            auto paintMore = [more]() {
                more->setStyleSheet(QStringLiteral("color: %1; border-radius: 14px;"
                                                   " border: 2px solid %2; background: %3;")
                                        .arg(UiTokens::qss(UITokens->textMuted()),
                                             UiTokens::qss(UITokens->surfaceRaised()),
                                             UiTokens::qss(UITokens->surfaceInput())));
            };
            paintMore();
            _themeRefreshers.append(paintMore);
            _fontBases.append({more, 10});
            stackLay->addSpacing(-8);
            stackLay->addWidget(more);
        }
        stackLay->addStretch();
        lay->addWidget(stackRow);

        auto* nameRow = new QWidget(this);
        auto* nameLay = new QHBoxLayout(nameRow);
        nameLay->setContentsMargins(0, 0, 0, 0);
        nameLay->setSpacing(6);
        for (int i = 0; i < shown; ++i) {
            const QJsonObject f = friends.at(i).toObject();
            const bool online = f.value(QLatin1String("online")).toBool(true);
            QString text = f.value(QLatin1String("name")).toString();
            const int uid = f.value(QLatin1String("uid")).toInt();
            if (uid > 0) {
                text += QStringLiteral(" · #%1").arg(uid);
            }
            if (!online) {
                text += QStringLiteral(" · 离线");
            }
            nameLay->addWidget(makeChip(text, false));
        }
        nameLay->addStretch();
        lay->addWidget(nameRow);
    }
    return box;
}

QWidget* ToolUiCard::buildNotices(const QJsonObject& data)
{
    auto* box = new QWidget(this);
    auto* lay = new QVBoxLayout(box);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(8);

    const QJsonArray notices = dataArray(data, "notices");
    lay->addWidget(buildHeader(dataString(data, "title").isEmpty()
                                   ? QStringLiteral("通知公告")
                                   : dataString(data, "title"),
                               dataString(data, "tool"),
                               notices.isEmpty() ? QString()
                                                 : QStringLiteral("%1 条").arg(notices.size())));

    if (notices.isEmpty()) {
        auto* empty = makeLabel(QStringLiteral("没有未读通知"), QStringLiteral("muted"), 12);
        empty->setAlignment(Qt::AlignCenter);
        lay->addWidget(empty);
        return box;
    }

    const int shown = qMin(3, notices.size());
    for (int i = 0; i < shown; ++i) {
        const QJsonObject n = notices.at(i).toObject();
        auto* row = new QWidget(this);
        auto* rowLay = new QHBoxLayout(row);
        rowLay->setContentsMargins(0, 3, 0, 3);
        rowLay->setSpacing(9);

        // 等级色点：与通知页同一套语义色
        auto* dot = new QWidget(this);
        dot->setFixedSize(6, 6);
        dot->setAttribute(Qt::WA_StyledBackground, true);
        dot->setStyleSheet(QStringLiteral("background: %1; border-radius: 3px;")
                               .arg(levelColor(n.value(QLatin1String("level")).toString()).name()));
        rowLay->addWidget(dot, 0, Qt::AlignTop);

        auto* textCol = new QVBoxLayout();
        textCol->setContentsMargins(0, 0, 0, 0);
        textCol->setSpacing(2);
        auto* titleLabel = makeLabel(n.value(QLatin1String("title")).toString(),
                                     QStringLiteral("title"), 12);
        titleLabel->setWordWrap(true);
        textCol->addWidget(titleLabel);
        QString sub = n.value(QLatin1String("content")).toString();
        const QString author = n.value(QLatin1String("author")).toString();
        if (!author.isEmpty()) {
            sub = author + QStringLiteral(" · ") + sub;
        }
        auto* subLabel = makeLabel(sub, QStringLiteral("muted"), 11);
        subLabel->setWordWrap(true);
        textCol->addWidget(subLabel);
        rowLay->addLayout(textCol, 1);

        if (n.value(QLatin1String("delivered")).toInt() == 0) {
            auto* unread = new QWidget(this);
            unread->setFixedSize(5, 5);
            unread->setAttribute(Qt::WA_StyledBackground, true);
            auto paintUnread = [unread]() {
                unread->setStyleSheet(QStringLiteral("background: %1; border-radius: 2px;")
                                          .arg(UiTokens::qss(UITokens->primary())));
            };
            paintUnread();
            _themeRefreshers.append(paintUnread);
            rowLay->addWidget(unread, 0, Qt::AlignVCenter);
        }
        lay->addWidget(row);
    }

    if (notices.size() > shown) {
        lay->addWidget(makeLabel(QStringLiteral("还有 %1 条").arg(notices.size() - shown),
                                 QStringLiteral("muted"), 11));
    }
    return box;
}

QWidget* ToolUiCard::buildReceipt(const QJsonObject& data)
{
    auto* box = new QWidget(this);
    auto* lay = new QVBoxLayout(box);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(6);

    const bool ok = data.value(QLatin1String("status")).toString() != QLatin1String("error");
    lay->addWidget(buildHeader(dataString(data, "title").isEmpty()
                                   ? QStringLiteral("操作回执")
                                   : dataString(data, "title"),
                               dataString(data, "tool"),
                               QString()));
    lay->addWidget(makeLabel(dataString(data, "text"),
                             ok ? QStringLiteral("title") : QStringLiteral("danger"),
                             12));
    return box;
}

void ToolUiCard::setFontScale(qreal scale)
{
    _fontScale = scale;
    for (const auto& entry : _fontBases) {
        QFont f = entry.first->font();
        f.setPixelSize(qMax(9, qRound(entry.second * scale)));
        entry.first->setFont(f);
    }
    // 标签换成换行/不换行的都可能改变高度，让布局按新尺寸重算
    adjustSize();
    updateGeometry();
    update();
}

void ToolUiCard::applyTheme()
{
    for (QLabel* label : _labels) {
        const QString role = label->property("uiRole").toString();
        label->setStyleSheet(QStringLiteral("color: %1;").arg(UiTokens::qss(roleColor(role))));
    }
    for (QLabel* chip : _chips) {
        chip->setStyleSheet(chipStyle());
    }
    for (const auto& refresh : _themeRefreshers) {
        refresh();
    }
    update();
}

void ToolUiCard::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = rect().adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    path.addRoundedRect(r, kCardRadius, kCardRadius);
    p.fillPath(path, UITokens->surfaceRaised());
    p.setPen(QPen(UITokens->border(), 1));
    p.drawPath(path);
}
