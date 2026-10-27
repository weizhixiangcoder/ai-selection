#include "ai/conversation.h"
#include "domain/contracts.h"
#include <QtTest>

using namespace Selection;
class ConversationTests : public QObject {
    Q_OBJECT
private slots:
    void customInstructionsSurviveRegenerationAndHistory()
    {
        Conversation conversation;
        conversation.reset("Synthetic selection");
        QVERIFY(conversation.prepare("解释", {}, false, "Synthetic first template").isEmpty());
        const auto original = conversation.messages();
        QVERIFY(conversation.complete("Synthetic answer"));
        QVERIFY(conversation.prepare({}, {}, true, "Changed template must not affect retry").isEmpty());
        QCOMPARE(conversation.messages(), original);
        QVERIFY(conversation.complete("Replacement answer"));
        QVERIFY(conversation.prepare("问 AI", "Followup", false, "Synthetic second template").isEmpty());
        QVERIFY(conversation.messages().at(2).toObject().value("content").toString().contains("Synthetic first template"));
        QVERIFY(conversation.messages().last().toObject().value("content").toString().contains("Synthetic second template"));
        QVERIFY(conversation.messages().first().toObject().value("content").toString().contains(QStringLiteral("不调用工具")));
    }
    void allSixSkillsHaveARequest()
    {
        for (const auto &skill : {QStringLiteral("解释"), QStringLiteral("翻译"), QStringLiteral("总结"), QStringLiteral("扩写"), QStringLiteral("润色"), QStringLiteral("问 AI")}) {
            Conversation conversation;
            conversation.reset(QStringLiteral("引用选区"));
            QCOMPARE(conversation.prepare(skill, QStringLiteral("用户问题")), QString());
            QVERIFY(conversation.active());
            const auto messages = conversation.messages();
            QCOMPARE(messages.size(), 3);
            QCOMPARE(messages.at(0).toObject().value("role").toString(), QStringLiteral("system"));
            QVERIFY(messages.at(1).toObject().value("content").toString().contains(QStringLiteral("引用选区")));
            QVERIFY(messages.at(2).toObject().value("content").toString().contains(skillPrompt(skill)));
            QVERIFY(conversation.complete(QStringLiteral("  回答\n")));
            QVERIFY(!conversation.active());
        }
    }
    void followupCarriesOnlyCurrentConversation()
    {
        Conversation conversation;
        conversation.reset(QStringLiteral("本次选区"));
        QVERIFY(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("第一问")).isEmpty());
        QVERIFY(conversation.complete(QStringLiteral("第一答")));
        QVERIFY(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("第二问")).isEmpty());
        const auto messages = conversation.messages();
        QCOMPARE(messages.size(), 5);
        QVERIFY(messages.at(1).toObject().value("content").toString().contains(QStringLiteral("本次选区")));
        QVERIFY(messages.at(2).toObject().value("content").toString().contains(QStringLiteral("第一问")));
        QCOMPARE(messages.at(3).toObject().value("role").toString(), QStringLiteral("assistant"));
        QCOMPARE(messages.at(3).toObject().value("content").toString(), QStringLiteral("第一答"));
        QVERIFY(messages.at(4).toObject().value("content").toString().contains(QStringLiteral("第二问")));
        QVERIFY(conversation.complete(QStringLiteral("第二答")));
        QVERIFY(conversation.historyText().contains(QStringLiteral("第一答")));
        conversation.reset(QStringLiteral("新选区"));
        QVERIFY(conversation.prepare(QStringLiteral("解释")).isEmpty());
        QCOMPARE(conversation.messages().size(), 3);
        QVERIFY(conversation.historyText().isEmpty());
    }
    void regenerateIsIdenticalAndReplacesRatherThanAppends()
    {
        Conversation conversation;
        conversation.reset(QStringLiteral("待总结文本"));
        QVERIFY(conversation.prepare(QStringLiteral("总结")).isEmpty());
        const auto original = conversation.messages();
        QVERIFY(conversation.complete(QStringLiteral("第一次总结")));
        QVERIFY(conversation.prepare({}, {}, true).isEmpty());
        QCOMPARE(conversation.messages(), original);
        QVERIFY(conversation.complete(QStringLiteral("新的总结")));
        QVERIFY(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("展开说明")).isEmpty());
        QCOMPARE(conversation.messages().size(), 5);
        QCOMPARE(conversation.messages().at(3).toObject().value("content").toString(), QStringLiteral("新的总结"));
    }
    void failedAndCancelledAttemptsDoNotBecomeHistory()
    {
        Conversation conversation;
        conversation.reset(QStringLiteral("选区"));
        QVERIFY(conversation.prepare(QStringLiteral("解释")).isEmpty());
        QCOMPARE(conversation.prepare(QStringLiteral("解释")), QStringLiteral("REQUEST_BUSY"));
        conversation.cancel();
        QVERIFY(!conversation.complete(QStringLiteral("迟到回答")));
        QVERIFY(conversation.prepare({}, {}, true).isEmpty());
        QCOMPARE(conversation.messages().size(), 3);
        QVERIFY(conversation.complete(QStringLiteral("完整回答")));
    }
    void limitsAndInvalidSelection()
    {
        Conversation conversation;
        QCOMPARE(conversation.prepare(QStringLiteral("解释")), QStringLiteral("SELECTION_INVALID"));
        conversation.reset(QStringLiteral("选区"));
        QCOMPARE(conversation.prepare(QStringLiteral("未知")), QStringLiteral("SKILL_INVALID"));
        QCOMPARE(conversation.prepare({}, {}, true), QStringLiteral("NOTHING_TO_REGENERATE"));
        QCOMPARE(conversation.prepare(QStringLiteral("问 AI")), QStringLiteral("QUESTION_EMPTY"));
        QCOMPARE(conversation.prepare(QStringLiteral("问 AI"), QString(2001, QChar(0x4e2d))), QStringLiteral("QUESTION_LIMIT"));
        for (int turn = 0; turn < Conversation::MaximumTurns; ++turn) {
            QVERIFY(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("问题 %1").arg(turn)).isEmpty());
            QVERIFY(conversation.complete(QStringLiteral("回答 %1").arg(turn)));
        }
        QCOMPARE(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("超出轮数")), QStringLiteral("CONVERSATION_TURN_LIMIT"));
        QVERIFY(conversation.prepare({}, {}, true).isEmpty());
    }
    void inputAndOutputBudgets()
    {
        Conversation conversation;
        conversation.reset(QStringLiteral("选区"));
        QVERIFY(conversation.prepare(QStringLiteral("解释")).isEmpty());
        QVERIFY(!conversation.complete(QString(MaximumOutputBytes + 1, QChar(0x61))));
        QVERIFY(conversation.complete(QString(Conversation::MaximumInputBytes, QChar(0x61))));
        QCOMPARE(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("问题")), QStringLiteral("CONVERSATION_INPUT_LIMIT"));
    }
    void cloudPrivacyIncludesPriorAnswersAndQuestions()
    {
        Conversation conversation;
        conversation.reset(QStringLiteral("普通引用"));
        QVERIFY(conversation.prepare(QStringLiteral("解释")).isEmpty());
        QVERIFY(conversation.cloudAllowed());
        QVERIFY(conversation.complete(QStringLiteral("sk-12345678901234567890")));
        QVERIFY(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("继续")).isEmpty());
        QVERIFY(!conversation.cloudAllowed());
        conversation.reset(QStringLiteral("普通引用"));
        QVERIFY(conversation.prepare(QStringLiteral("问 AI"), QStringLiteral("sk-12345678901234567890")).isEmpty());
        QVERIFY(!conversation.cloudAllowed());
    }
};
QTEST_GUILESS_MAIN(ConversationTests)
#include "conversation_tests.moc"
