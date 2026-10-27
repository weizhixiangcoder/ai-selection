#pragma once
#include <QPushButton>

namespace Selection {
class SelectionAnchor final : public QPushButton {
    Q_OBJECT
    Q_PROPERTY(qreal reveal READ reveal WRITE setReveal)
public:
    explicit SelectionAnchor(QWidget *parent = nullptr);
    qreal reveal() const { return reveal_; }
    void setReveal(qreal value);
protected:
    void showEvent(QShowEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
private:
    qreal reveal_ = 0;
};
}
