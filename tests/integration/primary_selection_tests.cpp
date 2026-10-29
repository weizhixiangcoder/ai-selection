#include "selection-agent/primaryselection.h"
#include "domain/processidentity.h"
#include <QCoreApplication>
#include <QSocketNotifier>
#include <QtTest>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <limits>
#include <unistd.h>
#include <xcb/xcb.h>
#include <xcb/xfixes.h>

using namespace Selection;
class PrimarySelectionTests : public QObject {
    Q_OBJECT
private:
    xcb_connection_t *reader_ = nullptr;
    xcb_connection_t *owner_ = nullptr;
    xcb_window_t window_ = 0;
    xcb_atom_t utf8_ = 0;
    xcb_atom_t clipboard_ = 0;
    std::unique_ptr<PrimarySelection> primary_;
    std::unique_ptr<QSocketNotifier> readerNotifier_;
    std::unique_ptr<QSocketNotifier> ownerNotifier_;
    QByteArray content_;
    QString mode_;
    xcb_selection_request_event_t held_{};
    int calls_ = 0;
    QString result_;
    static xcb_atom_t atom(xcb_connection_t *connection, const char *name)
    {
        auto *reply = xcb_intern_atom_reply(connection, xcb_intern_atom(connection, false, std::strlen(name), name), nullptr);
        const auto value = reply ? reply->atom : xcb_atom_t(XCB_ATOM_NONE);
        std::free(reply);
        return value;
    }
    void drain()
    {
        while (auto *event = xcb_poll_for_event(reader_)) {
            primary_->handle(event);
            std::free(event);
        }
    }
    void reply(const xcb_selection_request_event_t &request)
    {
        const auto type = mode_ == "wrong-type" ? xcb_atom_t(XCB_ATOM_STRING) : mode_ == "incr" ? atom(owner_, "INCR") : utf8_;
        xcb_change_property(owner_, XCB_PROP_MODE_REPLACE, request.requestor, request.property, type, 8, content_.size(), content_.constData());
        xcb_selection_notify_event_t response{};
        response.response_type = XCB_SELECTION_NOTIFY;
        response.requestor = request.requestor;
        response.selection = request.selection;
        response.target = mode_ == "wrong-target" ? xcb_atom_t(XCB_ATOM_STRING) : request.target;
        response.property = mode_ == "refused" ? xcb_atom_t(XCB_ATOM_NONE) : request.property;
        response.time = request.time;
        xcb_send_event(owner_, false, request.requestor, XCB_EVENT_MASK_NO_EVENT, reinterpret_cast<const char *>(&response));
        xcb_flush(owner_);
    }
    void takeOwnership()
    {
        xcb_set_selection_owner(owner_, XCB_WINDOW_NONE, XCB_ATOM_PRIMARY, XCB_CURRENT_TIME);
        xcb_set_selection_owner(owner_, window_, XCB_ATOM_PRIMARY, XCB_CURRENT_TIME);
        xcb_flush(owner_);
    }
    bool request()
    {
        return primary_->request(getpid(), 0, [this](const QString &value) { ++calls_; result_ = value; });
    }
private slots:
    void ownerWakeIsMetadataOnlyAndDeduplicated()
    {
        QSignalSpy changes(primary_.get(), &PrimarySelection::ownerChanged);
        const auto *extension = xcb_get_extension_data(reader_, &xcb_xfixes_id);
        QVERIFY(extension && extension->present);
        xcb_xfixes_selection_notify_event_t event{};
        event.response_type = extension->first_event + XCB_XFIXES_SELECTION_NOTIFY;
        event.subtype = XCB_XFIXES_SELECTION_EVENT_SET_SELECTION_OWNER;
        event.selection = XCB_ATOM_PRIMARY;
        event.owner = window_;
        event.selection_timestamp = 500;
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        QCOMPARE(changes.size(), 1);
        QVERIFY(changes.first().isEmpty());
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        QCOMPARE(changes.size(), 1);
        event.selection_timestamp = 501;
        event.response_type |= 0x80;
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        QCOMPARE(changes.size(), 1);
        event.response_type &= 0x7f;
        event.selection = clipboard_;
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        QCOMPARE(changes.size(), 1);
        event.selection = XCB_ATOM_PRIMARY;
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        QCOMPARE(changes.size(), 2);
        QCOMPARE(calls_, 0);
    }
    void initTestCase()
    {
        QCOMPARE(qEnvironmentVariable("AI_SELECTION_SYNTHETIC_SESSION"), "1");
        reader_ = xcb_connect(nullptr, nullptr);
        owner_ = xcb_connect(nullptr, nullptr);
        QVERIFY(!xcb_connection_has_error(reader_) && !xcb_connection_has_error(owner_));
        const auto root = xcb_setup_roots_iterator(xcb_get_setup(reader_)).data->root;
        primary_ = std::make_unique<PrimarySelection>(reader_, root);
        QVERIFY(primary_->available());
        utf8_ = atom(owner_, "UTF8_STRING");
        clipboard_ = atom(owner_, "CLIPBOARD");
        window_ = xcb_generate_id(owner_);
        xcb_create_window(owner_, XCB_COPY_FROM_PARENT, window_, root, 0, 0, 1, 1, 0, XCB_WINDOW_CLASS_INPUT_ONLY, XCB_COPY_FROM_PARENT, 0, nullptr);
        xcb_set_selection_owner(owner_, window_, clipboard_, XCB_CURRENT_TIME);
        xcb_flush(owner_);
        readerNotifier_ = std::make_unique<QSocketNotifier>(xcb_get_file_descriptor(reader_), QSocketNotifier::Read);
        connect(readerNotifier_.get(), &QSocketNotifier::activated, this, [this] { drain(); });
        ownerNotifier_ = std::make_unique<QSocketNotifier>(xcb_get_file_descriptor(owner_), QSocketNotifier::Read);
        connect(ownerNotifier_.get(), &QSocketNotifier::activated, this, [this] {
            while (auto *event = xcb_poll_for_event(owner_)) {
                if ((event->response_type & 0x7f) == XCB_SELECTION_REQUEST) {
                    const auto request = *reinterpret_cast<xcb_selection_request_event_t *>(event);
                    if (mode_ == "hold") held_ = request; else reply(request);
                }
                std::free(event);
            }
        });
    }
    void init()
    {
        primary_->cancel();
        drain();
        primary_->arm();
        calls_ = 0;
        result_.clear();
        held_ = {};
        content_ = "Synthetic primary text 中文";
        mode_ = "valid";
    }
    void freshOwnerAndSourceRequired()
    {
        takeOwnership();
        QTRY_VERIFY((drain(), primary_->freshFor(getpid(), 0)));
        QCOMPARE(primary_->freshnessStatus(getpid(), 0), "PRIMARY_FRESH");
        QVERIFY(relatedProcess(getpid(), getppid()));
        QVERIFY(!relatedProcess(getppid(), getpid()));
        QVERIFY(!primary_->freshFor(getppid() + 10000000, 0));
        QCOMPARE(primary_->freshnessStatus(getppid() + 10000000, 0), "PRIMARY_IDENTITY_MISMATCH");
        QVERIFY(!primary_->freshFor(getpid(), std::numeric_limits<qint64>::max()));
        QCOMPARE(primary_->freshnessStatus(getpid(), std::numeric_limits<qint64>::max()), "PRIMARY_TIMESTAMP_STALE");
        primary_->arm();
        QCOMPARE(primary_->freshnessStatus(getpid(), 0), "PRIMARY_REVISION_UNCHANGED");
        QVERIFY(!primary_->freshFor(getpid(), 0));
        QVERIFY(!request());
        QCOMPARE(calls_, 0);
    }
    void serverTimestampRequiresNewRevision()
    {
        const auto *extension = xcb_get_extension_data(reader_, &xcb_xfixes_id);
        QVERIFY(extension && extension->present);
        xcb_xfixes_selection_notify_event_t event{};
        event.response_type = extension->first_event + XCB_XFIXES_SELECTION_NOTIFY;
        event.subtype = XCB_XFIXES_SELECTION_EVENT_SET_SELECTION_OWNER;
        event.selection = XCB_ATOM_PRIMARY;
        event.owner = window_;
        const auto notify = [this, &event](quint32 timestamp) {
            event.selection_timestamp = timestamp;
            QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        };
        primary_->arm(100);
        notify(110);
        QVERIFY(primary_->freshFor(getpid(), 0));
        primary_->arm(100);
        QVERIFY(!primary_->freshFor(getpid(), 0));
        notify(110);
        QVERIFY(!primary_->freshFor(getpid(), 0));
        notify(90);
        QVERIFY(!primary_->freshFor(getpid(), 0));
        notify(120);
        QVERIFY(primary_->freshFor(getpid(), 0));
        notify(XCB_CURRENT_TIME);
        QVERIFY(!primary_->freshFor(getpid(), 0));
        primary_->arm(0xfffffff0);
        notify(20);
        QVERIFY(primary_->freshFor(getpid(), 0));
        primary_->arm(20);
        notify(0xfffffff0);
        QVERIFY(!primary_->freshFor(getpid(), 0));
    }
    void responses_data()
    {
        QTest::addColumn<QString>("mode");
        for (const auto *mode : {"valid", "wrong-target", "wrong-type", "incr", "refused", "invalid-utf8", "oversized"})
            QTest::newRow(mode) << QString::fromLatin1(mode);
    }
    void notificationBeforeQueuedPress_data()
    {
        QTest::addColumn<quint32>("press");
        QTest::addColumn<quint32>("ownership");
        QTest::addColumn<bool>("fresh");
        QTest::newRow("after-press") << quint32(100) << quint32(110) << true;
        QTest::newRow("equal-press") << quint32(100) << quint32(100) << true;
        QTest::newRow("before-press") << quint32(100) << quint32(90) << false;
        QTest::newRow("unknown-time") << quint32(100) << quint32(XCB_CURRENT_TIME) << false;
        QTest::newRow("wrap-after") << quint32(0xfffffff0) << quint32(20) << true;
        QTest::newRow("wrap-before") << quint32(20) << quint32(0xfffffff0) << false;
    }
    void notificationBeforeQueuedPress()
    {
        QFETCH(quint32, press);
        QFETCH(quint32, ownership);
        QFETCH(bool, fresh);
        const auto root = xcb_setup_roots_iterator(xcb_get_setup(reader_)).data->root;
        primary_ = std::make_unique<PrimarySelection>(reader_, root);
        const auto *extension = xcb_get_extension_data(reader_, &xcb_xfixes_id);
        xcb_xfixes_selection_notify_event_t event{};
        event.response_type = extension->first_event + XCB_XFIXES_SELECTION_NOTIFY;
        event.subtype = XCB_XFIXES_SELECTION_EVENT_SET_SELECTION_OWNER;
        event.selection = XCB_ATOM_PRIMARY;
        event.owner = window_;
        event.selection_timestamp = ownership;
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        primary_->arm(press);
        QCOMPARE(primary_->freshFor(getpid(), 0), fresh);
        QVERIFY(!primary_->freshFor(std::numeric_limits<qint64>::max(), 0));
        primary_->arm(press);
        QVERIFY(!primary_->freshFor(getpid(), 0));
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        QVERIFY(!primary_->freshFor(getpid(), 0));
    }
    void responses()
    {
        QFETCH(QString, mode);
        mode_ = mode;
        if (mode == "invalid-utf8") content_ = QByteArray::fromHex("c328");
        if (mode == "oversized") content_ = QByteArray(160 * 1024 + 1, 'A');
        takeOwnership();
        QTRY_VERIFY((drain(), primary_->freshFor(getpid(), 0)));
        QVERIFY(request());
        QVERIFY(!request());
        QTRY_COMPARE((drain(), calls_), 1);
        QCOMPARE(result_, mode == "valid" ? QString::fromUtf8(content_) : QString());
        auto *clipboard = xcb_get_selection_owner_reply(owner_, xcb_get_selection_owner(owner_, clipboard_), nullptr);
        QVERIFY(clipboard && clipboard->owner == window_);
        std::free(clipboard);
    }
    void previousArmAndCancelPreserveOrderingWatermark()
    {
        const auto root = xcb_setup_roots_iterator(xcb_get_setup(reader_)).data->root;
        primary_ = std::make_unique<PrimarySelection>(reader_, root);
        const auto *extension = xcb_get_extension_data(reader_, &xcb_xfixes_id);
        xcb_xfixes_selection_notify_event_t event{};
        event.response_type = extension->first_event + XCB_XFIXES_SELECTION_NOTIFY;
        event.subtype = XCB_XFIXES_SELECTION_EVENT_SET_SELECTION_OWNER;
        event.selection = XCB_ATOM_PRIMARY;
        event.owner = window_;
        event.selection_timestamp = 110;
        primary_->arm(80);
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        primary_->arm(100);
        QVERIFY(primary_->freshFor(getpid(), 0));
        primary_->arm(100);
        QVERIFY(!primary_->freshFor(getpid(), 0));
        primary_->cancel();
        primary_->arm(105);
        QVERIFY(!primary_->freshFor(getpid(), 0));
        event.selection_timestamp = 120;
        QVERIFY(primary_->handle(reinterpret_cast<const xcb_generic_event_t *>(&event)));
        primary_->arm(115);
        QVERIFY(primary_->freshFor(getpid(), 0));
    }
    void cancelledAndChangedOwnersCannotComplete()
    {
        mode_ = "hold";
        takeOwnership();
        QTRY_VERIFY((drain(), primary_->freshFor(getpid(), 0)));
        QVERIFY(request());
        QTRY_VERIFY(held_.requestor);
        primary_->cancel();
        reply(held_);
        QTest::qWait(40);
        drain();
        QCOMPARE(calls_, 0);
        held_ = {};
        QVERIFY(request());
        QTRY_VERIFY(held_.requestor);
        xcb_set_selection_owner(owner_, XCB_WINDOW_NONE, XCB_ATOM_PRIMARY, XCB_CURRENT_TIME);
        xcb_flush(owner_);
        QTRY_VERIFY((drain(), !primary_->freshFor(getpid(), 0)));
        reply(held_);
        QTRY_COMPARE((drain(), calls_), 1);
        QVERIFY(result_.isEmpty());
    }
    void cleanupTestCase()
    {
        readerNotifier_.reset();
        ownerNotifier_.reset();
        primary_.reset();
        if (reader_) xcb_disconnect(reader_);
        if (owner_) xcb_disconnect(owner_);
    }
};
QTEST_GUILESS_MAIN(PrimarySelectionTests)
#include "primary_selection_tests.moc"
