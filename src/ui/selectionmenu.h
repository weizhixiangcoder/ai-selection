#pragma once
#include <QPointer>
#include <QWidget>
#include "domain/featurepreferences.h"

class QPushButton;
namespace Selection {
class SelectionMenu : public QWidget {
    Q_OBJECT
public:
    explicit SelectionMenu(QWidget *parent = nullptr, const FeaturePreferences &preferences = {});
    ~SelectionMenu() override;
    void attachAnchor(QWidget *anchor);
    void openAt(const QPoint &position, const QRect &screenBounds, const QRect &sourceBounds = {});
    static QPoint boundedPosition(const QPoint &position, const QSize &size, const QRect &bounds);
signals:
    void skillRequested(const QString &skill);
    void hideSourceRequested();
    void settingsRequested();
    void dismissRequested();
protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;
private:
    void toggleMore();
    void positionMore();
    void moveGroup(const QPoint &position);
    void applyAppearance();
    QPushButton *handle_ = nullptr;
    QPushButton *moreButton_ = nullptr;
    QPointer<QWidget> more_;
    QPointer<QWidget> anchor_;
    QRect screenBounds_;
    QRect dragBounds_;
    QPoint dragOffset_;
    bool dragging_ = false;
    bool anchorOnRight_ = true;
};
}
