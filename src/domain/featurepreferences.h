#pragma once
#include <QMap>
#include <QSettings>
#include <QStringList>

namespace Selection {
struct FeaturePreferences {
    QStringList defaultSkills = {"解释", "翻译", "总结", "扩写"};
    QStringList moreSkills = {"润色", "问 AI"};
    QMap<QString, QString> templates;
    QString translationTarget = "auto";
    QString polishTone = "preserve";
    bool cloudUploads = true;
    bool confirmCloud = false;
    bool blockSensitive = false;
    bool primaryCompatibility = true;
    bool primaryCompatibilityAcknowledged = false;
    static QStringList skills();
    static FeaturePreferences load(QSettings &settings);
    QString validate() const;
    bool save(QSettings &settings) const;
    QString instruction(const QString &skill) const;
};
}
