#include "domain/contracts.h"
#include "ai/ollamaprovider.h"
#include "ai/openaiprovider.h"
#include <QtTest>

using namespace Selection;
class CoreTests : public QObject {
    Q_OBJECT
private slots:
    void primaryCompatibilityEligibility()
    {
        for (const auto &error : {"A11Y_UNAVAILABLE", "A11Y_TARGET_UNAVAILABLE", "SAFE_TARGET_UNAVAILABLE", "SELECT_UNAVAILABLE"})
            QVERIFY(mayUsePrimaryCompatibility(error));
        for (const auto &error : {"", "POLICY_BLOCKED", "ACCESSIBLE_DEFUNCT", "TARGET_INVALIDATED", "IDENTITY_MISMATCH",
            "SELECTION_TOO_LONG", "SELECTION_NOT_FRESH", "SELECTION_CHANGED", "SELECTION_RANGE_UNSUPPORTED", "UNKNOWN"})
            QVERIFY(!mayUsePrimaryCompatibility(error));
    }
    void cloudEndpointValidation()
    {
        QVERIFY(validCloudEndpoint(QUrl("https://api.openai.com/v1/responses")));
        QVERIFY(validCloudEndpoint(QUrl("https://fixture.invalid/custom/responses")));
        QCOMPARE(cloudEndpointError(QUrl()), "ENDPOINT_EMPTY");
        QCOMPARE(cloudEndpointError(QUrl("http://fixture.invalid/v1/responses")), "ENDPOINT_HTTPS_REQUIRED");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture.invalid/v1")), "ENDPOINT_RESPONSES_REQUIRED");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture.invalid/v1/chat/completions")), "ENDPOINT_RESPONSES_REQUIRED");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture.invalid/v1/responses?fixture=1")), "ENDPOINT_QUERY_FORBIDDEN");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture.invalid/v1/responses?")), "ENDPOINT_QUERY_FORBIDDEN");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture.invalid/v1/responses#fixture")), "ENDPOINT_FRAGMENT_FORBIDDEN");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture.invalid/v1/responses#")), "ENDPOINT_FRAGMENT_FORBIDDEN");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture@fixture.invalid/v1/responses")), "ENDPOINT_CREDENTIALS_FORBIDDEN");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture.invalid:0/v1/responses")), "ENDPOINT_PORT_INVALID");
        QCOMPARE(cloudEndpointError(QUrl("https://fixture.invalid/bad path/responses", QUrl::StrictMode)), "ENDPOINT_INVALID");
    }
    void selectionLimits()
    {
        QVERIFY(!validSelection(" \n\t..."));
        QVERIFY(validSelection(QStringLiteral("中文🙂")));
        QVERIFY(validSelection("  code = 123;\n"));
        QVERIFY(validSelection(QString(20000, 'a')));
        QVERIFY(!validSelection(QString(20001, 'a')));
        QCOMPARE(classify("sk-12345678901234567890"), Privacy::LocalOnly);
        QCOMPARE(classify("ordinary text"), Privacy::Normal);
    }
    void loopbackOnly()
    {
        QVERIFY(validLoopbackEndpoint(QUrl("http://127.0.0.1:11434/api/chat")));
        QVERIFY(validLoopbackEndpoint(QUrl("http://[::1]:11434/api/chat")));
        for (const auto &address : {"https://example.com/api/chat", "http://localhost/api/chat", "http://127.0.0.1/api/chat?key=x", "http://user:pass@127.0.0.1/api/chat", "http://127.0.0.1/v1"})
            QVERIFY(!validLoopbackEndpoint(QUrl(address)));
    }
    void fallbackGuards()
    {
        FallbackContext allowed{Mode::LocalPreferred, Privacy::Normal, true, true, true, false, true, true, true, true, "CONNECTION_REFUSED"};
        QVERIFY(mayFallback(allowed));
        for (int mask = 0; mask < 2048; ++mask) {
            auto value = allowed;
            value.mode = mask & 1 ? Mode::LocalPreferred : Mode::LocalOnly;
            value.privacy = mask & 2 ? Privacy::Normal : Privacy::LocalOnly;
            value.cloudEnabled = mask & 4;
            value.cloudConfigured = mask & 8;
            value.fallbackEnabled = mask & 16;
            value.cancelled = !(mask & 32);
            value.sessionActive = mask & 64;
            value.deadlineRemaining = mask & 128;
            value.localAttempt = mask & 256;
            value.cloudUnused = mask & 512;
            value.error = mask & 1024 ? "STREAM_INTERRUPTED" : "SAFETY_REFUSAL";
            QCOMPARE(mayFallback(value), mask == 2047);
        }
    }
    void stateGraph()
    {
        for (auto terminal : {State::Completed, State::Failed, State::Cancelled})
            for (int target = 0; target <= int(State::Cancelled); ++target)
                QVERIFY(!mayTransition(terminal, State(target), true));
        QVERIFY(!mayTransition(State::Streaming, State::FallbackPending));
        QVERIFY(mayTransition(State::Streaming, State::FallbackPending, true));
        QVERIFY(!mayTransition(State::CloudConnecting, State::FallbackPending, true));
        QVERIFY(mayTransition(State::Idle, State::Preparing));
        QVERIFY(!mayTransition(State::Idle, State::Failed));
    }
    void ndjsonEveryByte()
    {
        const QByteArray wire = QStringLiteral("{\"message\":{\"content\":\"  中文🙂\\n\"},\"done\":false}\r\n{\"message\":{\"content\":\" tail \"},\"done\":true,\"done_reason\":\"stop\"}").toUtf8();
        NdjsonDecoder decoder;
        for (const char byte : wire) QVERIFY(decoder.feed(QByteArray(1, byte)));
        QVERIFY(decoder.finish());
        QCOMPARE(decoder.text(), QStringLiteral("  中文🙂\n tail "));
    }
    void ndjsonFailureBoundaries()
    {
        NdjsonDecoder interrupted;
        QVERIFY(interrupted.feed("{\"message\":{\"content\":\"partial\"},\"done\":false}\n"));
        QVERIFY(!interrupted.finish());
        QCOMPARE(interrupted.error(), "STREAM_INTERRUPTED");
        NdjsonDecoder truncated;
        QVERIFY(!truncated.feed("{\"done\":true,\"done_reason\":\"length\"}\n"));
        NdjsonDecoder invalid;
        QVERIFY(!invalid.feed("data: invalid\n"));
        NdjsonDecoder huge;
        QVERIFY(!huge.feed(QByteArray(256 * 1024 + 1, 'x')));
        NdjsonDecoder empty;
        QVERIFY(empty.feed("{\"done\":true,\"done_reason\":\"stop\"}\n"));
        QVERIFY(!empty.finish());
        NdjsonDecoder duplicate;
        QVERIFY(!duplicate.feed("{\"done\":true,\"done_reason\":\"stop\"}\n{\"done\":true}\n"));
    }
    void ndjsonSchemaAndLimits()
    {
        for (const auto &line : {"{\"done\":\"true\"}\n", "{\"done\":false}\n", "{\"done\":false,\"message\":[]}\n",
                 "{\"done\":false,\"message\":{\"content\":12}}\n", "{\"done\":false,\"message\":{\"content\":\"x\",\"role\":\"user\"}}\n"}) {
            NdjsonDecoder decoder;
            QVERIFY(!decoder.feed(line));
            QCOMPARE(decoder.error(), "PROTOCOL_INVALID");
        }
        NdjsonDecoder invalidUtf8;
        QVERIFY(!invalidUtf8.feed(QByteArray("{\"message\":{\"content\":\"") + char(0xff) + "\"},\"done\":false}\n"));
        QCOMPARE(invalidUtf8.error(), "PROTOCOL_INVALID");
        NdjsonDecoder output;
        const auto line = QByteArray("{\"message\":{\"content\":\"") + QByteArray(MaximumOutputBytes + 1, 'a') + "\"},\"done\":false}\n";
        QVERIFY(!output.feed(line));
        QCOMPARE(output.error(), "OUTPUT_LIMIT");
    }
};
QTEST_GUILESS_MAIN(CoreTests)
#include "core_tests.moc"
