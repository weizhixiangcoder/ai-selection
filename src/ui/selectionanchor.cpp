#include "selectionanchor.h"
#include <QPainter>
#include <QLinearGradient>
#include <QPropertyAnimation>
#include <QShowEvent>

namespace Selection {
SelectionAnchor::SelectionAnchor(QWidget *parent) : QPushButton("AI", parent)
{
    setObjectName("selectionAnchor");
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TranslucentBackground);
    setFocusPolicy(Qt::NoFocus);
    setAccessibleName(tr("打开 AI 划词菜单"));
    setFixedSize(42, 42);
    setCursor(Qt::PointingHandCursor);
}
void SelectionAnchor::setReveal(qreal value) { reveal_ = qBound(qreal(0), value, qreal(1)); update(); }
void SelectionAnchor::showEvent(QShowEvent *event)
{
    QPushButton::showEvent(event);
    auto *animation = new QPropertyAnimation(this, "reveal", this);
    animation->setDuration(160);
    animation->setStartValue(0.0);
    animation->setEndValue(1.0);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}
void SelectionAnchor::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setOpacity(reveal_);
    painter.translate(width() / 2.0, height() / 2.0);
    const auto scale = 0.88 + 0.12 * reveal_;
    painter.scale(scale, scale);
    QLinearGradient gradient(-21, -21, 21, 21);
    gradient.setColorAt(0, QColor(isDown() ? "#4269dd" : underMouse() ? "#638aff" : "#4f7cff"));
    gradient.setColorAt(1, QColor(isDown() ? "#682bd4" : underMouse() ? "#8a50f2" : "#7c3aed"));
    painter.setPen(Qt::NoPen);
    painter.setBrush(gradient);
    painter.drawEllipse(QRectF(-21, -21, 42, 42));
    auto labelFont = font();
    labelFont.setPixelSize(16);
    labelFont.setBold(true);
    painter.setFont(labelFont);
    painter.setPen(Qt::white);
    painter.drawText(QRectF(-21, -21, 42, 42), Qt::AlignCenter, text());
}
}
