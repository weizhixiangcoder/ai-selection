#include "selectionmenu.h"
#include "applicationinit.h"
#include <QApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPushButton>
#include <QVBoxLayout>

namespace Selection {
SelectionMenu::SelectionMenu(QWidget *parent, const FeaturePreferences &preferences)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus)
{
    const auto configuration = preferences.validate().isEmpty() ? preferences : FeaturePreferences{};
    setObjectName("selectionMenu");
    setAttribute(Qt::WA_ShowWithoutActivating);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(8, 8, 8, 8);
    row->setSpacing(4);
    handle_ = new QPushButton(QStringLiteral("⠿"), this);
    handle_->setObjectName("dragHandle");
    handle_->setFixedWidth(28);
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
    auto *close = new QPushButton(tr("关闭"), this);
    close->setObjectName("closeButton");
    close->setAccessibleName(close->text());
    close->setFocusPolicy(Qt::NoFocus);
    row->addWidget(close);
    connect(close, &QPushButton::clicked, this, &SelectionMenu::dismissRequested);
    more_ = new QWidget(this, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    more_->setObjectName("selectionMoreMenu");
    more_->setAttribute(Qt::WA_ShowWithoutActivating);
    auto *column = new QVBoxLayout(more_);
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
    qApp->installEventFilter(this);
}
SelectionMenu::~SelectionMenu() = default;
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
    dragBounds_ = intersection.width() >= width() && intersection.height() >= height() ? intersection : screenBounds;
    move(boundedPosition(position, size(), dragBounds_));
    show();
}
void SelectionMenu::toggleMore()
{
    if (more_->isVisible()) { more_->hide(); return; }
    more_->adjustSize();
    auto position = mapToGlobal(QPoint(width() - more_->width(), height()));
    if (position.y() + more_->height() > screenBounds_.bottom() + 1) position.setY(y() - more_->height());
    more_->move(boundedPosition(position, more_->size(), screenBounds_));
    more_->show();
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
        more_->hide();
        return true;
    }
    if (dragging_ && event->type() == QEvent::MouseMove) {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        move(boundedPosition(mouse->globalPosition().toPoint() - dragOffset_, size(), dragBounds_));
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
