#include "selectionanchor.h"
#include <QPainter>
#include <QPropertyAnimation>
#include <QRegion>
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
    setFixedSize(40, 40);
    setMask(QRegion(rect(), QRegion::Ellipse));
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
    painter.setPen(palette().color(QPalette::Mid));
    painter.setBrush(palette().color(isDown() ? QPalette::Midlight : QPalette::Button));
    painter.drawEllipse(QRectF(-19.5, -19.5, 39, 39));
    painter.setPen(palette().color(QPalette::ButtonText));
    painter.drawText(QRectF(-20, -20, 40, 40), Qt::AlignCenter, text());
}
}
