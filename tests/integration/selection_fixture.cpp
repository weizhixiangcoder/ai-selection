#include <QApplication>
#include <QDBusConnection>
#include <QLineEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

class SyntheticControl : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "internal.SelectionFixture")
public:
    explicit SyntheticControl(QLineEdit *edit) : edit_(edit) { }
public slots:
    void Select()
    {
        edit_->deselect();
        QTimer::singleShot(100, edit_, [this] { edit_->selectAll(); });
    }
private:
    QLineEdit *edit_;
};

int main(int argc, char **argv)
{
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
    SyntheticControl control(editable);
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
