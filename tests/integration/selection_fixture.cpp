#include <QApplication>
#include "ui/applicationinit.h"
#include <QDBusConnection>
#include <QClipboard>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTimer>
#include <QTextStream>
#include <QVBoxLayout>
#include <QWidget>

class SyntheticDesktop : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.deepin.dde.XEventMonitor1")
public slots:
    QString RegisterFullScreen() { return "0123456789abcdef0123456789abcdef"; }
    bool UnregisterArea(const QString &) { return true; }
    void Press(int horizontal, int vertical) { emit ButtonPress(1, horizontal, vertical, RegisterFullScreen()); }
    void Release(int horizontal, int vertical) { emit ButtonRelease(1, horizontal, vertical, RegisterFullScreen()); }
signals:
    void ButtonPress(int button, int horizontal, int vertical, const QString &area);
    void ButtonRelease(int button, int horizontal, int vertical, const QString &area);
};

class SyntheticSession : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "com.deepin.SessionManager")
    Q_PROPERTY(bool Locked READ locked)
public:
    bool locked() const { return false; }
};

class SyntheticControl : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "internal.SelectionFixture")
public:
    explicit SyntheticControl(QLineEdit *edit, const QList<QLineEdit *> &controls, QPlainTextEdit *viewport)
        : edit_(edit), controls_(controls), viewport_(viewport) { }
public slots:
    uint UnboundPopup()
    {
        auto *popup = new QWidget;
        popup->setAttribute(Qt::WA_DeleteOnClose);
        popup->resize(300, 60);
        popup->show();
        return uint(popup->winId());
    }
    void Select()
    {
        edit_->deselect();
        QTimer::singleShot(100, edit_, [this] { edit_->selectAll(); });
    }
    void ClearSelections()
    {
        for (auto *control : controls_) control->deselect();
        auto cursor = viewport_->textCursor();
        cursor.clearSelection();
        viewport_->setTextCursor(cursor);
    }
    void SelectAfter(int delay)
    {
        if (delay < 0 || delay > 2000) return;
        edit_->setFocus(Qt::OtherFocusReason);
        edit_->deselect();
        QTimer::singleShot(delay, edit_, [this] { edit_->selectAll(); });
    }
    void SelectControl(const QString &name)
    {
        for (auto *control : controls_) if (control->accessibleName() == name) {
            control->setFocus(Qt::OtherFocusReason);
            control->selectAll();
        }
        if (viewport_->accessibleName() == name) {
            viewport_->setFocus(Qt::OtherFocusReason);
            viewport_->selectAll();
        }
    }
    void SelectPrimaryControl()
    {
        for (auto *control : controls_) control->deselect();
        edit_->selectAll();
        edit_->deselect();
        QApplication::clipboard()->setText(QStringLiteral("SAFE_PRIMARY 中文 terminal/browser synthetic text"), QClipboard::Selection);
    }
    void SetSelectionLength(int characters)
    {
        if (characters < 0 || characters > 60000) return;
        edit_->setText(characters ? QString(characters, QChar('a')) : QStringLiteral("  SAFE 中文🙂 tail  "));
        if (characters) edit_->selectAll(); else edit_->deselect();
    }
    void SelectRange(const QString &name, int start, int length)
    {
        for (auto *control : controls_) if (control->accessibleName() == name && start >= 0 && length > 0
            && start + length <= control->text().size()) control->setSelection(start, length);
    }
    QVariantMap PrimaryPoint() const
    {
        const auto point = edit_->mapToGlobal(edit_->rect().center());
        return {{"x", point.x()}, {"y", point.y()}};
    }
    qulonglong SourceWindow() const { return edit_->window()->winId(); }
    QVariantMap ControlPoint(const QString &name) const
    {
        QWidget *target = nullptr;
        for (auto *control : controls_) if (control->accessibleName() == name) target = control;
        if (viewport_->accessibleName() == name) target = viewport_;
        if (!target) return {};
        const auto point = target->mapToGlobal(target->rect().center());
        return {{"x", point.x()}, {"y", point.y()}};
    }
private:
    QLineEdit *edit_;
    QList<QLineEdit *> controls_;
    QPlainTextEdit *viewport_;
};

int main(int argc, char **argv)
{
    Selection::configureHighDpi();
    QApplication application(argc, argv);
    if (application.arguments().contains("--embedded-shell")) {
        QWidget shell;
        QWidget sibling;
        QWidget container(&shell);
        shell.resize(1100, 800);
        sibling.resize(1100, 800);
        container.setGeometry(0, 0, 1100, 800);
        container.show();
        shell.show();
        QTextStream(stdout) << qulonglong(shell.winId()) << Qt::endl;
        QTextStream(stdout) << qulonglong(sibling.winId()) << Qt::endl;
        QTextStream(stdout) << qulonglong(container.winId()) << Qt::endl;
        return application.exec();
    }
    const bool desktopServices = application.arguments().contains("--desktop-services");
    if (desktopServices && qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION") != "1") return 64;
    SyntheticDesktop desktop;
    SyntheticSession session;
    if (desktopServices) {
        auto bus = QDBusConnection::sessionBus();
        if (!bus.registerService("org.deepin.dde.XEventMonitor1")
            || !bus.registerObject("/org/deepin/dde/XEventMonitor1", &desktop, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals)
            || !bus.registerService("com.deepin.SessionManager")
            || !bus.registerObject("/com/deepin/SessionManager", &session, QDBusConnection::ExportAllProperties)) return 3;
        return application.exec();
    }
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
    auto *viewport = new QPlainTextEdit("SAFE_VIEWPORT_TEXT");
    viewport->setAccessibleName("safe-viewport");
    layout->addWidget(viewport);
    if (application.arguments().contains("--guard-layout")) {
        window.resize(1000, 700);
        window.move(0, 0);
        layout->setContentsMargins(11, 11, 350, 170);
    }
    SyntheticControl control(editable, {editable, readOnly, password}, viewport);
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
