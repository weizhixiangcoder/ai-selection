#pragma once
#include <QJsonArray>
#include <QList>
#include <QString>
#include <functional>

namespace Selection {
class Conversation {
public:
    static constexpr int MaximumTurns = 20;
    static constexpr qsizetype MaximumInputBytes = 64 * 1024;
    void reset(const QString &selection = {});
    QString prepare(const QString &skill, const QString &question = {}, bool regenerate = false, const QString &instruction = {});
    bool complete(const QString &answer);
    void cancel();
    bool active() const { return active_; }
    bool canRegenerate() const { return !lastSkill_.isEmpty(); }
    const QString &skill() const { return lastSkill_; }
    const QJsonArray &messages() const { return messages_; }
    bool cloudAllowed() const;
    QString historyText(const std::function<QString(const QString &)> &label = {}) const;
private:
    struct Turn { QString skill; QString question; QString answer; QString instruction; };
    QString selection_;
    QList<Turn> turns_;
    QList<Turn> pendingBase_;
    QString lastSkill_;
    QString lastQuestion_;
    QString lastInstruction_;
    QJsonArray messages_;
    bool active_ = false;
};
}
