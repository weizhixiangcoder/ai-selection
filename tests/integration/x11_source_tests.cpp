#include "selection-agent/x11selectionsource.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QtTest>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

using namespace Selection;
Q_DECLARE_METATYPE(Selection::X11SourceIdentity)
namespace {
enum class QueryPhase { None, Attributes, Coordinates };
QueryPhase measuredPhase = QueryPhase::None;
int issuedQueries = 0;
int firstReplyQueries = 0;
int issuedAncestry = 0;
int ancestryBeforeFirstReply = 0;
void queryIssued(QueryPhase phase)
{
    if (measuredPhase == phase) ++issuedQueries;
}
void queryReplied(QueryPhase phase)
{
    if (measuredPhase == phase && !firstReplyQueries) {
        firstReplyQueries = issuedQueries;
        ancestryBeforeFirstReply = issuedAncestry;
    }
}
}
extern "C" {
xcb_get_window_attributes_cookie_t __real_xcb_get_window_attributes(xcb_connection_t *, xcb_window_t);
xcb_get_window_attributes_reply_t *__real_xcb_get_window_attributes_reply(xcb_connection_t *, xcb_get_window_attributes_cookie_t, xcb_generic_error_t **);
xcb_translate_coordinates_cookie_t __real_xcb_translate_coordinates(xcb_connection_t *, xcb_window_t, xcb_window_t, int16_t, int16_t);
xcb_translate_coordinates_reply_t *__real_xcb_translate_coordinates_reply(xcb_connection_t *, xcb_translate_coordinates_cookie_t, xcb_generic_error_t **);
xcb_get_geometry_cookie_t __real_xcb_get_geometry(xcb_connection_t *, xcb_drawable_t);
xcb_query_tree_cookie_t __real_xcb_query_tree(xcb_connection_t *, xcb_window_t);
xcb_get_window_attributes_cookie_t __wrap_xcb_get_window_attributes(xcb_connection_t *connection, xcb_window_t window)
{
    queryIssued(QueryPhase::Attributes);
    return __real_xcb_get_window_attributes(connection, window);
}
xcb_get_window_attributes_reply_t *__wrap_xcb_get_window_attributes_reply(xcb_connection_t *connection, xcb_get_window_attributes_cookie_t cookie, xcb_generic_error_t **error)
{
    queryReplied(QueryPhase::Attributes);
    return __real_xcb_get_window_attributes_reply(connection, cookie, error);
}
xcb_translate_coordinates_cookie_t __wrap_xcb_translate_coordinates(xcb_connection_t *connection, xcb_window_t source, xcb_window_t destination, int16_t horizontal, int16_t vertical)
{
    queryIssued(QueryPhase::Coordinates);
    return __real_xcb_translate_coordinates(connection, source, destination, horizontal, vertical);
}
xcb_translate_coordinates_reply_t *__wrap_xcb_translate_coordinates_reply(xcb_connection_t *connection, xcb_translate_coordinates_cookie_t cookie, xcb_generic_error_t **error)
{
    queryReplied(QueryPhase::Coordinates);
    return __real_xcb_translate_coordinates_reply(connection, cookie, error);
}
xcb_get_geometry_cookie_t __wrap_xcb_get_geometry(xcb_connection_t *connection, xcb_drawable_t drawable)
{
    queryIssued(QueryPhase::Coordinates);
    return __real_xcb_get_geometry(connection, drawable);
}
xcb_query_tree_cookie_t __wrap_xcb_query_tree(xcb_connection_t *connection, xcb_window_t window)
{
    queryIssued(QueryPhase::Attributes);
    if (measuredPhase == QueryPhase::Attributes) ++issuedAncestry;
    return __real_xcb_query_tree(connection, window);
}
}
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
    void matchesOnlyApprovedWpsWriter_data()
    {
        QTest::addColumn<X11SourceIdentity>("host");
        QTest::addColumn<X11SourceIdentity>("document");
        QTest::addColumn<QByteArray>("windowClass");
        QTest::addColumn<bool>("expected");
        const X11SourceIdentity host{101, 201, "/opt/kingsoft/wps-office/office6/wpsoffice", "1001"};
        const X11SourceIdentity document{102, 202, "/opt/kingsoft/wps-office/office6/wps", "1002"};
        const QByteArray writerClass("wps\0wps\0", 8);
        QTest::newRow("approved-writer") << host << document << writerClass << true;
        auto changed = document;
        changed.startTime = host.startTime;
        QTest::newRow("same-start-time-distinct-processes") << host << changed << writerClass << true;
        QTest::newRow("reversed-processes") << document << host << writerClass << false;
        QTest::newRow("missing-host") << X11SourceIdentity{} << document << writerClass << false;
        QTest::newRow("missing-document") << host << X11SourceIdentity{} << writerClass << false;
        for (const bool changeHost : {true, false}) {
            const QByteArray prefix = changeHost ? "host-" : "document-";
            const auto reject = [&](const char *name, const X11SourceIdentity &identity) {
                QTest::newRow((prefix + name).constData()) << (changeHost ? identity : host)
                    << (changeHost ? document : identity) << writerClass << false;
            };
            auto identity = changeHost ? host : document;
            identity.pid = 0;
            reject("missing-pid", identity);
            identity.pid = -1;
            reject("negative-pid", identity);
            identity.pid = changeHost ? document.pid : host.pid;
            reject("same-pid", identity);
            identity = changeHost ? host : document;
            identity.window = 0;
            reject("missing-window", identity);
            identity.window = changeHost ? document.window : host.window;
            reject("same-window", identity);
            identity = changeHost ? host : document;
            identity.startTime.clear();
            reject("missing-start-time", identity);
            identity = changeHost ? host : document;
            identity.executable.clear();
            reject("missing-executable", identity);
            const QString executable = changeHost ? host.executable : document.executable;
            const QList<QPair<QByteArray, QString>> paths{
                {"pdf", "/opt/kingsoft/wps-office/office6/wpspdf"},
                {"spreadsheet", "/opt/kingsoft/wps-office/office6/et"},
                {"presentation", "/opt/kingsoft/wps-office/office6/wpp"},
                {"wrong-module", changeHost ? document.executable : host.executable},
                {"forged-directory", "/tmp/" + QFileInfo(executable).fileName()},
                {"forged-prefix", "/tmp" + executable},
                {"executable-prefix", executable + "-forged"},
                {"path-prefix", "/opt/kingsoft/wps-office/office6-forged/" + QFileInfo(executable).fileName()},
                {"relative-path", QFileInfo(executable).fileName()},
                {"noncanonical-path", "/opt/kingsoft/wps-office/office6/./" + QFileInfo(executable).fileName()}
            };
            for (const auto &path : paths) {
                identity.executable = path.second;
                reject(path.first.constData(), identity);
            }
        }
        const QList<QPair<QByteArray, QByteArray>> classes{
            {"missing-class", {}},
            {"bare-name", "wps"},
            {"missing-final-nul", QByteArray("wps\0wps", 7)},
            {"missing-separator", QByteArray("wpswps\0", 7)},
            {"missing-instance", QByteArray("\0wps\0", 5)},
            {"missing-class-name", QByteArray("wps\0\0", 5)},
            {"pdf-class", QByteArray("wpspdf\0wpspdf\0", 14)},
            {"spreadsheet-class", QByteArray("et\0et\0", 6)},
            {"presentation-class", QByteArray("wpp\0wpp\0", 8)},
            {"shell-class", QByteArray("wpsoffice\0wpsoffice\0", 20)},
            {"wrong-instance", QByteArray("fake\0wps\0", 9)},
            {"wrong-class-name", QByteArray("wps\0fake\0", 9)},
            {"case-sensitive", QByteArray("wps\0Wps\0", 8)},
            {"class-prefix", writerClass + "forged"},
            {"extra-nul", writerClass + '\0'},
            {"class-at-limit", writerClass + QByteArray(248, '\0')},
            {"class-over-limit", writerClass + QByteArray(249, '\0')}
        };
        for (const auto &windowClass : classes)
            QTest::newRow(windowClass.first.constData()) << host << document << windowClass.second << false;
    }
    void matchesOnlyApprovedWpsWriter()
    {
        QFETCH(X11SourceIdentity, host);
        QFETCH(X11SourceIdentity, document);
        QFETCH(QByteArray, windowClass);
        QFETCH(bool, expected);
        QCOMPARE(X11SelectionSource::matchesWpsWriter(host, document, windowClass), expected);
    }
    void fixtureCannotImpersonateWpsWriter_data()
    {
        QTest::addColumn<QByteArray>("windowClass");
        QTest::addColumn<quint32>("type");
        QTest::addColumn<quint8>("format");
        QTest::newRow("missing") << QByteArray{} << quint32(XCB_ATOM_NONE) << quint8(8);
        QTest::newRow("writer-class") << QByteArray("wps\0wps\0", 8) << quint32(XCB_ATOM_STRING) << quint8(8);
        QTest::newRow("missing-final-nul") << QByteArray("wps\0wps", 7) << quint32(XCB_ATOM_STRING) << quint8(8);
        QTest::newRow("wrong-type") << QByteArray("wps\0wps\0", 8) << quint32(XCB_ATOM_CARDINAL) << quint8(8);
        QTest::newRow("wrong-format") << QByteArray("wps\0wps\0", 8) << quint32(XCB_ATOM_STRING) << quint8(16);
        QTest::newRow("at-limit") << (QByteArray("wps\0wps\0", 8) + QByteArray(248, '\0')) << quint32(XCB_ATOM_STRING) << quint8(8);
        QTest::newRow("over-limit") << (QByteArray("wps\0wps\0", 8) + QByteArray(249, '\0')) << quint32(XCB_ATOM_STRING) << quint8(8);
    }
    void fixtureCannotImpersonateWpsWriter()
    {
        QFETCH(QByteArray, windowClass);
        QFETCH(quint32, type);
        QFETCH(quint8, format);
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        QVERIFY(binding.valid());
        QVERIFY(binding.embedded());
        QVERIFY(binding.host().executable != "/opt/kingsoft/wps-office/office6/wpsoffice");
        QVERIFY(binding.document().executable != "/opt/kingsoft/wps-office/office6/wps");
        const auto restore = qScopeGuard([&] {
            xcb_delete_property(connection_, document_, XCB_ATOM_WM_CLASS);
            synchronize();
        });
        if (type == XCB_ATOM_NONE) xcb_delete_property(connection_, document_, XCB_ATOM_WM_CLASS);
        else xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, document_, XCB_ATOM_WM_CLASS,
            type, format, windowClass.size() / (format / 8), windowClass.constData());
        synchronize();
        QVERIFY(binding.valid());
        QVERIFY(!binding.wpsWriter());
        binding.clear();
        QVERIFY(!binding.wpsWriter());
    }
    void wpsWriterRequiresValidEmbeddedBinding()
    {
        X11SelectionSource binding(connection_, root_);
        QVERIFY(!binding.wpsWriter());
        QVERIFY(binding.bind(host_, 200, 200));
        xcb_unmap_window(connection_, document_);
        synchronize();
        QVERIFY(binding.embedded());
        QVERIFY(!binding.valid());
        QVERIFY(!binding.wpsWriter());
        QVERIFY(binding.bind(host_, 200, 200));
        QVERIFY(binding.valid());
        QVERIFY(!binding.embedded());
        QVERIFY(!binding.wpsWriter());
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
    void independentQueriesAreQueuedBeforeWaiting_data()
    {
        QTest::addColumn<bool>("coordinates");
        QTest::newRow("path-visibility") << false;
        QTest::newRow("coordinate-and-geometry") << true;
    }
    void independentQueriesAreQueuedBeforeWaiting()
    {
        QFETCH(bool, coordinates);
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        issuedQueries = firstReplyQueries = 0;
        issuedAncestry = ancestryBeforeFirstReply = 0;
        measuredPhase = coordinates ? QueryPhase::Coordinates : QueryPhase::Attributes;
        const auto restore = qScopeGuard([] { measuredPhase = QueryPhase::None; });
        QVERIFY(coordinates ? binding.containsPoint(200, 200) : binding.valid());
        QVERIFY2(firstReplyQueries >= (coordinates ? 2 : 5), "independent queries must be sent before their first reply wait");
        if (!coordinates) QVERIFY(ancestryBeforeFirstReply >= 2);
    }
    void missingPathReplyDoesNotBreakSubsequentQueries()
    {
        const auto temporaryHost = xcb_generate_id(connection_);
        const auto temporaryChild = xcb_generate_id(connection_);
        xcb_create_window(connection_, XCB_COPY_FROM_PARENT, temporaryHost, root_, 0, 0, 400, 300, 0,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        xcb_create_window(connection_, XCB_COPY_FROM_PARENT, temporaryChild, temporaryHost, 0, 0, 400, 300, 0,
            XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
        const quint32 pid = getpid();
        xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, temporaryHost, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &pid);
        xcb_map_window(connection_, temporaryHost);
        xcb_map_window(connection_, temporaryChild);
        synchronize();
        const auto cleanup = qScopeGuard([&] { xcb_destroy_window(connection_, temporaryHost); synchronize(); });
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(temporaryHost, 200, 200));
        xcb_destroy_window(connection_, temporaryChild);
        synchronize();
        for (int iteration = 0; iteration < 32; ++iteration) QVERIFY(!binding.valid());
        xcb_unmap_window(connection_, temporaryHost);
        synchronize();
        QVERIFY(binding.bind(host_, 200, 200));
        QVERIFY(binding.valid());
        QVERIFY(binding.containsPoint(200, 200));
    }
    void reparentingBreaksOriginalPath()
    {
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        xcb_reparent_window(connection_, document_, host_, 0, 0);
        synchronize();
        QVERIFY(!binding.valid());
    }
    void identityChangeAfterBindingIsRejected_data()
    {
        QTest::addColumn<bool>("hostChanged");
        QTest::newRow("host") << true;
        QTest::newRow("document") << false;
    }
    void identityChangeAfterBindingIsRejected()
    {
        QFETCH(bool, hostChanged);
        X11SelectionSource binding(connection_, root_);
        QVERIFY(binding.bind(host_, 200, 200));
        const auto window = hostChanged ? host_ : document_;
        const quint32 original = hostChanged ? getpid() : documentProcess_.processId();
        const quint32 forged = hostChanged ? documentProcess_.processId() : getpid();
        const auto restore = qScopeGuard([&] {
            xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, window, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &original);
            synchronize();
        });
        xcb_change_property(connection_, XCB_PROP_MODE_REPLACE, window, pidAtom_, XCB_ATOM_CARDINAL, 32, 1, &forged);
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
