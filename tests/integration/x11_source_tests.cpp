#include "selection-agent/x11selectionsource.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QtTest>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

using namespace Selection;
class X11SourceTests : public QObject {
    Q_OBJECT
private:
    xcb_connection_t *connection_ = nullptr;
    xcb_window_t root_ = 0;
    xcb_window_t host_ = 0;
    xcb_window_t container_ = 0;
    xcb_window_t document_ = 0;
    xcb_window_t sibling_ = 0;
    xcb_atom_t pidAtom_ = 0;
    QProcess documentProcess_;
    void synchronize()
    {
        std::free(xcb_get_input_focus_reply(connection_, xcb_get_input_focus(connection_), nullptr));
    }
private slots:
    void initTestCase()
    {
        QCOMPARE(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION"), "1");
        connection_ = xcb_connect(nullptr, nullptr);
        QVERIFY(!xcb_connection_has_error(connection_));
        root_ = xcb_setup_roots_iterator(xcb_get_setup(connection_)).data->root;
        const char name[] = "_NET_WM_PID";
        auto *reply = xcb_intern_atom_reply(connection_, xcb_intern_atom(connection_, false, sizeof(name) - 1, name), nullptr);
        QVERIFY(reply);
        pidAtom_ = reply->atom;
        std::free(reply);
        host_ = xcb_generate_id(connection_);
        container_ = xcb_generate_id(connection_);
        xcb_create_window(connection_, XCB_COPY_FROM_PARENT, host_, root_, 0, 0, 1000, 700, 0,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        xcb_create_window(connection_, XCB_COPY_FROM_PARENT, container_, host_, 0, 0, 1000, 700, 0,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        const quint32 pid = getpid();
        xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, host_, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &pid);
        xcb_map_window(connection_, host_);
        xcb_map_window(connection_, container_);
        synchronize();
        documentProcess_.start(QCoreApplication::applicationDirPath() + "/selection-fixture", {"--embedded-shell"});
        QVERIFY(documentProcess_.waitForStarted());
        QVERIFY(documentProcess_.waitForReadyRead(5000));
        document_ = documentProcess_.readLine().trimmed().toUInt();
        QVERIFY(document_);
        if (!documentProcess_.canReadLine()) QVERIFY(documentProcess_.waitForReadyRead(5000));
        sibling_ = documentProcess_.readLine().trimmed().toUInt();
        QVERIFY(sibling_);
        if (!documentProcess_.canReadLine()) QVERIFY(documentProcess_.waitForReadyRead(5000));
        const auto nativeChild = documentProcess_.readLine().trimmed().toUInt();
        QVERIFY(nativeChild);
        const quint32 documentPid = documentProcess_.processId();
        xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, nativeChild, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &documentPid);
        synchronize();
    }
    void init()
    {
        xcb_unmap_window(connection_, sibling_);
        xcb_map_window(connection_, host_);
        xcb_map_window(connection_, container_);
        xcb_reparent_window(connection_, document_, container_, 0, 0);
        xcb_map_window(connection_, document_);
        synchronize();
    }
    void bindsActualEmbeddedDocumentNotCurrentPointer()
    {
        xcb_warp_pointer(connection_, XCB_WINDOW_NONE, root_, 0, 0, 0, 0, 1020, 750);
        synchronize();
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        QVERIFY(binding.embedded());
        QCOMPARE(binding.host().pid, qint64(getpid()));
        QCOMPARE(binding.document().pid, documentProcess_.processId());
        QCOMPARE(binding.document().window, document_);
        QVERIFY(binding.valid());
        QVERIFY(binding.watches(container_));
    }
    void rejectsForgedDeclaredPid()
    {
        const quint32 forged = documentProcess_.processId();
        xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, host_, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &forged);
        synchronize();
        const auto restore = qScopeGuard([&] {
            const quint32 actual = getpid();
            xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, host_, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &actual);
            synchronize();
        });
        X11SelectionSource binding(connection_, root_);
        QVERIFY(!binding.bind(host_, 200, 200));
        QVERIFY(!binding.valid());
    }
    void reparentingBreaksOriginalPath()
    {
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        xcb_reparent_window(connection_, document_, host_, 0, 0);
        synchronize();
        QVERIFY(!binding.valid());
    }
    void rejectsMissingAndForgedDocumentIdentity_data()
    {
        QTest::addColumn<bool>("missing");
        QTest::newRow("missing") << true;
        QTest::newRow("forged-host-pid") << false;
    }
    void rejectsMissingAndForgedDocumentIdentity()
    {
        QFETCH(bool, missing);
        const quint32 hostPid = getpid();
        if (missing) xcb_delete_property(connection_, document_, pidAtom_);
        else xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, document_, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &hostPid);
        synchronize();
        const auto restore = qScopeGuard([&] {
            const quint32 actual = documentProcess_.processId();
            xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, document_, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &actual);
            synchronize();
        });
        X11SelectionSource binding(connection_, root_);
        QVERIFY(!binding.bind(host_, 200, 200));
        QVERIFY(!binding.valid());
    }
    void rejectsCoordinatesOutsideHost_data()
    {
        QTest::addColumn<int>("horizontal");
        QTest::newRow("outside") << 1500;
        QTest::newRow("overflow") << 40000;
    }
    void rejectsCoordinatesOutsideHost()
    {
        QFETCH(int, horizontal);
        X11SelectionSource binding(connection_, root_);
        QVERIFY(!binding.bind(host_, horizontal, 200));
    }
    void unrelatedWindowIsNeverInBinding()
    {
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        QVERIFY(!binding.watches(root_));
        binding.clear();
        QVERIFY(!binding.valid());
        QVERIFY(!binding.watches(document_));
    }
    void unmappedPathIsInvalid_data()
    {
        QTest::addColumn<int>("position");
        QTest::newRow("host") << 0;
        QTest::newRow("container") << 1;
        QTest::newRow("document") << 2;
    }
    void unmappedPathIsInvalid()
    {
        QFETCH(int, position);
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        const auto window = QVector<xcb_window_t>{host_, container_, document_}.at(position);
        xcb_unmap_window(connection_, window);
        synchronize();
        QVERIFY(!binding.valid());
        if (binding.bind(host_, 200, 200)) QCOMPARE(binding.document().window, host_);
    }
    void rejectsReturnToHostClient()
    {
        const auto child = xcb_generate_id(connection_);
        xcb_create_window(connection_, XCB_COPY_FROM_PARENT, child, document_, 0, 0, 1000, 700, 0,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        const quint32 pid = getpid();
        xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, child, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &pid);
        xcb_map_window(connection_, child);
        synchronize();
        const auto cleanup = qScopeGuard([&] { xcb_destroy_window(connection_, child); synchronize(); });
        X11SelectionSource binding(connection_, root_);
        QVERIFY(!binding.bind(host_, 200, 200));
    }
    void overlappingSameClientDocumentIsNotOriginal()
    {
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        QVERIFY(binding.containsPoint(200, 200));
        xcb_reparent_window(connection_, sibling_, container_, 0, 0);
        xcb_map_window(connection_, sibling_);
        const quint32 above = XCB_STACK_MODE_ABOVE;
        xcb_configure_window(connection_, sibling_, XCB_CONFIG_WINDOW_STACK_MODE, &above);
        synchronize();
        QVERIFY(!binding.containsPoint(200, 200));
    }
    void cleanupTestCase()
    {
        documentProcess_.terminate();
        QVERIFY(documentProcess_.waitForFinished());
        xcb_destroy_window(connection_, host_);
        xcb_disconnect(connection_);
    }
};
QTEST_GUILESS_MAIN(X11SourceTests)
#include "x11_source_tests.moc"
