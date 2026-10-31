#include "selectionmenu.h"
#include "applicationinit.h"
#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace Selection {
namespace {
void paintSurface(QWidget *widget, qreal radius)
{
    QPainter painter(widget);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF card = QRectF(widget->rect()).adjusted(6, 6, -6, -6);
    painter.setPen(Qt::NoPen);
    for (int spread = 5; spread > 0; --spread) {
        painter.setBrush(QColor(19, 31, 56, 5 + (5 - spread) * 2));
        painter.drawRoundedRect(card.adjusted(-spread, -spread + 2, spread, spread + 2), radius + spread, radius + spread);
    }
    const bool dark = widget->palette().color(QPalette::Window).lightness() < 128;
    painter.setBrush(QColor(dark ? "#252b38" : "#ffffff"));
    painter.setPen(QColor(dark ? "#41495b" : "#e5eaf3"));
    painter.drawRoundedRect(card, radius, radius);
}
class MoreSurface final : public QWidget {
public:
    explicit MoreSurface(QWidget *parent) : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus) {}
protected:
    void paintEvent(QPaintEvent *) override { paintSurface(this, 16); }
};
}
SelectionMenu::SelectionMenu(QWidget *parent, const FeaturePreferences &preferences)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
{
    const auto configuration = preferences.validate().isEmpty() ? preferences : FeaturePreferences{};
    setObjectName("selectionMenu");
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(14, 14, 14, 14);
    row->setSpacing(6);
    handle_ = new QPushButton(QStringLiteral("⠿"), this);
    handle_->setObjectName("dragHandle");
    handle_->setFixedSize(32, 32);
    handle_->setFocusPolicy(Qt::NoFocus);
    handle_->setCursor(Qt::OpenHandCursor);
    handle_->setToolTip(tr("拖拽移动划词窗口"));
    handle_->setAccessibleName(tr("拖拽移动划词窗口"));
    handle_->installEventFilter(this);
    row->addWidget(handle_);
    for (const auto &skill : configuration.defaultSkills) {
        auto *button = new QPushButton(skillLabel(skill), this);
        button->setFocusPolicy(Qt::NoFocus);
        button->setAccessibleName(skillLabel(skill));
        row->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, skill] { emit skillRequested(skill); });
    }
    moreButton_ = new QPushButton(tr("更多"), this);
    moreButton_->setObjectName("moreButton");
    moreButton_->setAccessibleName(tr("更多划词操作"));
    moreButton_->setFocusPolicy(Qt::NoFocus);
    row->addWidget(moreButton_);
    connect(moreButton_, &QPushButton::clicked, this, &SelectionMenu::toggleMore);
    auto *close = new QPushButton(QStringLiteral("×"), this);
    close->setObjectName("closeButton");
    close->setAccessibleName(tr("关闭"));
    close->setToolTip(tr("关闭"));
    close->setFixedSize(32, 32);
    close->setFocusPolicy(Qt::NoFocus);
    row->addWidget(close);
    connect(close, &QPushButton::clicked, this, &SelectionMenu::dismissRequested);
    more_ = new MoreSurface(this);
    more_->setObjectName("selectionMoreMenu");
    more_->setAttribute(Qt::WA_ShowWithoutActivating);
    more_->setAttribute(Qt::WA_TranslucentBackground);
    more_->setMinimumWidth(210);
    auto *column = new QVBoxLayout(more_);
    column->setContentsMargins(14, 14, 14, 14);
    column->setSpacing(2);
    for (const auto &skill : configuration.moreSkills) {
        auto *button = new QPushButton(skillLabel(skill), more_);
        button->setFocusPolicy(Qt::NoFocus);
        button->setAccessibleName(skillLabel(skill));
        column->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, skill] { emit skillRequested(skill); });
    }
    auto *separator = new QFrame(more_);
    separator->setFrameShape(QFrame::HLine);
    column->addWidget(separator);
    auto *hide = new QPushButton(tr("对此应用隐藏"), more_);
    auto *settings = new QPushButton(tr("更多设置"), more_);
    for (auto *button : {hide, settings}) {
        button->setFocusPolicy(Qt::NoFocus);
        button->setAccessibleName(button->text());
        column->addWidget(button);
    }
    connect(hide, &QPushButton::clicked, this, &SelectionMenu::hideSourceRequested);
    connect(settings, &QPushButton::clicked, this, &SelectionMenu::settingsRequested);
    applyAppearance();
    qApp->installEventFilter(this);
}
SelectionMenu::~SelectionMenu() = default;
void SelectionMenu::applyAppearance()
{
    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const auto text = dark ? "#e8ecf7" : "#344054";
    const auto hover = dark ? "#364465" : "#edf2ff";
    const auto muted = dark ? "#b5bed1" : "#667085";
    const auto handle = dark ? "#343c4d" : "#f2f4f7";
    const auto sheet = QStringLiteral(
        "QPushButton { color:%1; background:transparent; border:0; border-radius:16px; padding:9px 12px; font-size:13px; font-weight:600; }"
        "QPushButton:hover { background:%2; color:%3; }"
        "QPushButton#dragHandle, QPushButton#closeButton { color:%4; padding:0; }"
        "QPushButton#dragHandle { background:%5; }"
        "QPushButton#closeButton { font-size:22px; font-weight:400; }"
        "QWidget#selectionMoreMenu QPushButton { text-align:left; border-radius:9px; padding:11px 12px; }"
        "QFrame { color:%5; }").arg(text, hover, dark ? "#b7caff" : "#3158d4", muted, handle);
    if (styleSheet() != sheet) setStyleSheet(sheet);
    update();
    if (more_) more_->update();
}
void SelectionMenu::paintEvent(QPaintEvent *) { paintSurface(this, (height() - 12) / 2.0); }
void SelectionMenu::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange) applyAppearance();
}
void SelectionMenu::attachAnchor(QWidget *anchor) { anchor_ = anchor; }
QPoint SelectionMenu::boundedPosition(const QPoint &position, const QSize &size, const QRect &bounds)
{
    return {qBound(bounds.left(), position.x(), qMax(bounds.left(), bounds.right() - size.width() + 1)),
        qBound(bounds.top(), position.y(), qMax(bounds.top(), bounds.bottom() - size.height() + 1))};
}
void SelectionMenu::openAt(const QPoint &position, const QRect &screenBounds, const QRect &sourceBounds)
{
    adjustSize();
    screenBounds_ = screenBounds;
    const auto intersection = sourceBounds.intersected(screenBounds);
    const auto groupWidth = width() + (anchor_ ? anchor_->width() + 8 : 0);
    dragBounds_ = intersection.width() >= groupWidth && intersection.height() >= height() ? intersection : screenBounds;
    if (anchor_) {
        anchorOnRight_ = position.x() - width() - 8 >= dragBounds_.left();
        const auto menuPosition = anchorOnRight_ ? position - QPoint(width() + 8, (height() - anchor_->height()) / 2)
            : position + QPoint(anchor_->width() + 8, -(height() - anchor_->height()) / 2);
        moveGroup(menuPosition);
    } else moveGroup(position);
    show();
}
void SelectionMenu::moveGroup(const QPoint &position)
{
    const QPoint offset = anchor_ ? QPoint(anchorOnRight_ ? width() + 8 : -anchor_->width() - 8,
        (height() - anchor_->height()) / 2) : QPoint();
    const QRect group = anchor_ ? rect().united(QRect(offset, anchor_->size())) : rect();
    move(boundedPosition(position + group.topLeft(), group.size(), dragBounds_) - group.topLeft());
    if (anchor_) anchor_->move(pos() + offset);
    if (more_ && more_->isVisible()) positionMore();
}
void SelectionMenu::toggleMore()
{
    if (more_->isVisible()) { more_->hide(); return; }
    more_->adjustSize();
    positionMore();
    more_->show();
}
void SelectionMenu::positionMore()
{
    const QRect menuBounds(mapToGlobal(QPoint(0, 0)), size());
    const QRect groupBounds = anchor_ ? menuBounds.united(QRect(anchor_->mapToGlobal(QPoint(0, 0)), anchor_->size())) : menuBounds;
    const int gap = 6;
    const int right = menuBounds.right() - more_->width() + 1;
    const int left = menuBounds.left();
    const int below = menuBounds.bottom() + gap;
    const int above = menuBounds.top() - more_->height() - gap + 1;
    const QList<QPoint> candidates{
        QPoint(right, below),
        QPoint(left, below),
        QPoint(right, above),
        QPoint(left, above),
    };
    for (const auto &candidate : candidates) {
        const QRect bounds(candidate, more_->size());
        if (screenBounds_.contains(bounds) && !bounds.intersects(groupBounds)) {
            more_->move(candidate);
            return;
        }
    }
    more_->move(boundedPosition(candidates.first(), more_->size(), screenBounds_));
}
bool SelectionMenu::eventFilter(QObject *object, QEvent *event)
{
    if (isVisible() && event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
        emit dismissRequested();
        return true;
    }
    if (object != handle_) return QWidget::eventFilter(object, event);
    if (event->type() == QEvent::MouseButtonPress) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        if (mouse->button() != Qt::LeftButton) return false;
        dragging_ = true;
        handle_->grabMouse();
        dragOffset_ = mouse->globalPosition().toPoint() - pos();
        handle_->setCursor(Qt::ClosedHandCursor);
        return true;
    }
    if (dragging_ && event->type() == QEvent::MouseMove) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        moveGroup(mouse->globalPosition().toPoint() - dragOffset_);
        return true;
    }
    if (dragging_ && event->type() == QEvent::MouseButtonRelease) {
        dragging_ = false;
        handle_->releaseMouse();
        handle_->setCursor(Qt::OpenHandCursor);
        return true;
    }
    return QWidget::eventFilter(object, event);
}
void SelectionMenu::hideEvent(QHideEvent *event)
{
    if (dragging_) { dragging_ = false; handle_->releaseMouse(); handle_->setCursor(Qt::OpenHandCursor); }
    if (more_) more_->hide();
    QWidget::hideEvent(event);
}
}
