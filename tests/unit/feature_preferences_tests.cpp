#include "domain/featurepreferences.h"
#include "domain/contracts.h"
#include <QTemporaryDir>
#include <QtTest>

using namespace Selection;
class FeaturePreferencesTests : public QObject {
    Q_OBJECT
private slots:
    void defaultsAndRoundTrip()
    {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("features.ini"), QSettings::IniFormat);
        auto value = FeaturePreferences::load(settings);
        QCOMPARE(value.defaultSkills, QStringList({"解释", "翻译", "总结", "扩写"}));
        QVERIFY(value.cloudUploads && !value.confirmCloud && !value.blockSensitive);
        QVERIFY(value.primaryCompatibility);
        QVERIFY(!value.primaryCompatibilityAcknowledged);
        value.primaryCompatibility = false;
        value.defaultSkills = {"问 AI", "解释", "翻译", "润色"};
        value.moreSkills = {"总结"};
        value.templates.insert("解释", "Synthetic custom instruction");
        value.translationTarget = "en_US";
        value.polishTone = "academic";
        value.cloudUploads = false;
        value.confirmCloud = true;
        value.blockSensitive = true;
        QVERIFY(value.save(settings));
        QSettings reloaded(directory.filePath("features.ini"), QSettings::IniFormat);
        const auto restored = FeaturePreferences::load(reloaded);
        QCOMPARE(restored.defaultSkills, value.defaultSkills);
        QCOMPARE(restored.moreSkills, value.moreSkills);
        QCOMPARE(restored.templates, value.templates);
        QCOMPARE(restored.translationTarget, "en_US");
        QCOMPARE(restored.polishTone, "academic");
        QVERIFY(!restored.cloudUploads && restored.confirmCloud && restored.blockSensitive);
        QVERIFY(!restored.primaryCompatibility);
        QVERIFY(!restored.primaryCompatibilityAcknowledged);
    }
    void compatibilityConsentRoundTripAndDisable()
    {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("features.ini"), QSettings::IniFormat);
        auto value = FeaturePreferences::load(settings);
        value.primaryCompatibilityAcknowledged = true;
        QVERIFY(value.save(settings));
        QSettings reloaded(directory.filePath("features.ini"), QSettings::IniFormat);
        QVERIFY(FeaturePreferences::load(reloaded).primaryCompatibilityAcknowledged);
        value.primaryCompatibility = false;
        QVERIFY(value.save(settings));
        QVERIFY(!settings.value("capture/primaryCompatibilityAcknowledged").toBool());
        value.primaryCompatibility = true;
        value.primaryCompatibilityAcknowledged = false;
        QVERIFY(value.save(settings));
        QVERIFY(!FeaturePreferences::load(settings).primaryCompatibilityAcknowledged);
    }
    void invalidValuesNeverSave()
    {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("features.ini"), QSettings::IniFormat);
        FeaturePreferences value;
        QVERIFY(value.save(settings));
        value.defaultSkills.removeLast();
        QCOMPARE(value.validate(), "DEFAULT_SKILLS_COUNT");
        QVERIFY(!value.save(settings));
        QCOMPARE(FeaturePreferences::load(settings).defaultSkills.size(), 4);
        value = {};
        value.moreSkills << "解释";
        QCOMPARE(value.validate(), "SKILL_CONFIGURATION_INVALID");
        value = {};
        value.templates.insert("解释", " ");
        QCOMPARE(value.validate(), "PROMPT_TEMPLATE_INVALID");
        value.templates["解释"] = QString(4001, QChar('x'));
        QCOMPARE(value.validate(), "PROMPT_TEMPLATE_INVALID");
    }
    void corruptFeaturesDoNotRelaxPrivacy()
    {
        QTemporaryDir directory;
        QSettings settings(directory.filePath("features.ini"), QSettings::IniFormat);
        settings.setValue("features/defaultSkills", QStringList{"unknown"});
        settings.setValue("privacy/cloudUploads", false);
        settings.setValue("privacy/blockSensitive", true);
        settings.setValue("capture/primaryCompatibility", false);
        const auto value = FeaturePreferences::load(settings);
        QCOMPARE(value.defaultSkills.size(), 4);
        QVERIFY(!value.cloudUploads && value.blockSensitive);
        QVERIFY(!value.primaryCompatibility);
    }
    void instructionsAndLengthBoundaries()
    {
        FeaturePreferences value;
        value.translationTarget = "zh_CN";
        QVERIFY(value.instruction("翻译").contains(QStringLiteral("目标语言：简体中文")));
        QVERIFY(!value.instruction("翻译").contains(QStringLiteral("中文译为英文")));
        for (const auto &tone : {"formal", "concise", "casual", "business", "academic"}) {
            value.polishTone = tone;
            QVERIFY(value.validate().isEmpty());
            QVERIFY(value.instruction("润色").contains(QStringLiteral("润色语气")));
        }
        QCOMPARE(selectionError(QString(20000, 'a')), QString());
        QCOMPARE(selectionError(QString(20001, 'a')), "SELECTION_TOO_LONG");
        QCOMPARE(selectionError(" \n..."), "SELECTION_INVALID");
    }
};
QTEST_GUILESS_MAIN(FeaturePreferencesTests)
#include "feature_preferences_tests.moc"
