#include "featurepreferences.h"
#include "contracts.h"
#include <QSet>

namespace Selection {
QStringList FeaturePreferences::skills() { return {"解释", "翻译", "总结", "扩写", "润色", "问 AI"}; }
QString FeaturePreferences::validate() const
{
    if (defaultSkills.size() != 4 || QSet<QString>(defaultSkills.begin(), defaultSkills.end()).size() != 4) return "DEFAULT_SKILLS_COUNT";
    QSet<QString> seen;
    for (const auto &skill : defaultSkills + moreSkills) {
        if (!skills().contains(skill) || seen.contains(skill)) return "SKILL_CONFIGURATION_INVALID";
        seen.insert(skill);
    }
    if (!QStringList{"auto", "zh_CN", "en_US"}.contains(translationTarget)) return "TRANSLATION_TARGET_INVALID";
    if (!QStringList{"preserve", "formal", "concise", "casual", "business", "academic"}.contains(polishTone)) return "POLISH_TONE_INVALID";
    for (auto entry = templates.begin(); entry != templates.end(); ++entry)
        if (!skills().contains(entry.key()) || entry.value().trimmed().isEmpty() || entry.value().toUcs4().size() > 4000)
            return "PROMPT_TEMPLATE_INVALID";
    return {};
}
FeaturePreferences FeaturePreferences::load(QSettings &settings)
{
    FeaturePreferences value;
    value.defaultSkills = settings.value("features/defaultSkills", value.defaultSkills).toStringList();
    value.moreSkills = settings.value("features/moreSkills", value.moreSkills).toStringList();
    value.translationTarget = settings.value("features/translationTarget", "auto").toString();
    value.polishTone = settings.value("features/polishTone", "preserve").toString();
    for (const auto &skill : skills()) {
        const auto text = settings.value("features/prompts/" + skill).toString();
        if (!text.isEmpty()) value.templates.insert(skill, text);
    }
    if (!value.validate().isEmpty()) value = FeaturePreferences{};
    value.cloudUploads = settings.value("privacy/cloudUploads", true).toBool();
    value.confirmCloud = settings.value("privacy/confirmCloud", false).toBool();
    value.blockSensitive = settings.value("privacy/blockSensitive", false).toBool();
    value.primaryCompatibility = settings.value("capture/primaryCompatibility", true).toBool();
    value.primaryCompatibilityAcknowledged = value.primaryCompatibility
        && settings.value("capture/primaryCompatibilityAcknowledged", false).toBool();
    return value;
}
bool FeaturePreferences::save(QSettings &settings) const
{
    if (!validate().isEmpty()) return false;
    settings.setValue("features/defaultSkills", defaultSkills);
    settings.setValue("features/moreSkills", moreSkills);
    settings.setValue("features/translationTarget", translationTarget);
    settings.setValue("features/polishTone", polishTone);
    settings.remove("features/prompts");
    for (auto entry = templates.begin(); entry != templates.end(); ++entry) settings.setValue("features/prompts/" + entry.key(), entry.value());
    settings.setValue("privacy/cloudUploads", cloudUploads);
    settings.setValue("privacy/confirmCloud", confirmCloud);
    settings.setValue("privacy/blockSensitive", blockSensitive);
    settings.setValue("capture/primaryCompatibility", primaryCompatibility);
    settings.setValue("capture/primaryCompatibilityAcknowledged", primaryCompatibility && primaryCompatibilityAcknowledged);
    settings.sync();
    return settings.status() == QSettings::NoError;
}
QString FeaturePreferences::instruction(const QString &skill) const
{
    auto text = templates.value(skill, skillPrompt(skill));
    if (skill == "翻译") {
        if (translationTarget != "auto" && !templates.contains(skill))
            text = QStringLiteral("忠实翻译引用材料，保留格式与换行，术语准确、表达自然，不附加解释。");
        if (translationTarget == "zh_CN") text += QStringLiteral("\n目标语言：简体中文。只输出译文，保留换行和格式，不附加解释。");
        else if (translationTarget == "en_US") text += QStringLiteral("\n目标语言：英语。只输出译文，保留换行和格式，不附加解释。");
    }
    if (skill == "润色") {
        static const QMap<QString, QString> tones = {{"preserve", "保持原文语气"}, {"formal", "正式"}, {"concise", "简洁"},
            {"casual", "口语"}, {"business", "商务"}, {"academic", "学术"}};
        text += QStringLiteral("\n润色语气：%1。保持原意，不编造事实，只输出可直接使用的正文。").arg(tones.value(polishTone));
    }
    return text;
}
}
