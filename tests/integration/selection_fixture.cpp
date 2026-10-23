#include <QApplication>
#include "ui/applicationinit.h"
#include <QDBusConnection>
#include <QApplication>
#include <QClipboard>
#include <QLineEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

class SyntheticControl : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "internal.SelectionFixture")
public:
    explicit SyntheticControl(QLineEdit *edit, const QList<QLineEdit *> &controls) : edit_(edit), controls_(controls) { }
public slots:
    void Select()
    {
        edit_->deselect();
        QTimer::singleShot(100, edit_, [this] { edit_->selectAll(); });
    }
    void SelectControl(const QString &name)
    {
        for (auto *control : controls_) if (control->accessibleName() == name) control->selectAll();
    }
    void SelectPrimaryControl()
    {
        for (auto *control : controls_) control->deselect();
        edit_->selectAll();
        edit_->deselect();
        QApplication::clipboard()->setText(QStringLiteral("SAFE_PRIMARY 中文 terminal/browser synthetic text"), QClipboard::Selection);
    }
    QVariantMap PrimaryPoint() const
    {
        const auto point = edit_->mapToGlobal(edit_->rect().center());
        return {{"x", point.x()}, {"y", point.y()}};
    }
private:
    QLineEdit *edit_;
    QList<QLineEdit *> controls_;
};

int main(int argc, char **argv)
{
    Selection::configureHighDpi();
    QApplication application(argc, argv);
    QWidget window;
    window.setWindowTitle("AI selection synthetic fixture");
    auto *layout = new QVBoxLayout(&window);
    auto *editable = new QLineEdit(QStringLiteral("  SAFE 中文🙂 tail  "));
    editable->setAccessibleName("safe-editable");
    auto *readOnly = new QLineEdit("SAFE_READ_ONLY");
    readOnly->setAccessibleName("safe-readonly");
    readOnly->setReadOnly(true);
    auto *password = new QLineEdit("SAFE_FAKE_PASSWORD");
    password->setAccessibleName("safe-password");
    password->setEchoMode(QLineEdit::Password);
    for (auto *control : {editable, readOnly, password}) layout->addWidget(control);
    SyntheticControl control(editable, {editable, readOnly, password});
    if (qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") == "1") {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerService("internal.SelectionFixture") || !bus.registerObject("/fixture", &control, QDBusConnection::ExportAllSlots)) return 3;
    }
    window.show();
    QTimer::singleShot(700, &window, [editable, readOnly, password] {
        for (auto *control : {editable, readOnly, password}) control->selectAll();
    });
    return application.exec();
}
#include "selection_fixture.moc"
