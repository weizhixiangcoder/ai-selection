#pragma once
#include <QJsonObject>
#include <QString>
#include <QUrl>

namespace Selection {
constexpr qsizetype MaximumFrameBytes = 1024 * 1024;
constexpr qsizetype MaximumSelectionBytes = 256 * 1024;
constexpr qsizetype MaximumOutputBytes = 128 * 1024;
constexpr int MaximumCharacters = 20000;
constexpr int NormalCharacters = 5000;
enum class Privacy { Normal, LocalOnly, Restricted };
enum class Mode { LocalPreferred, LocalOnly, CloudOnly };
enum class State { Idle, Preparing, LocalConnecting, CloudConnecting, Streaming, FallbackPending, Completed, Failed, Cancelled };
struct FallbackContext {
    Mode mode = Mode::LocalOnly;
    Privacy privacy = Privacy::Restricted;
    bool cloudEnabled = false;
    bool cloudConfigured = false;
    bool fallbackEnabled = false;
    bool cancelled = false;
    bool sessionActive = false;
    bool deadlineRemaining = false;
    bool localAttempt = false;
    bool cloudUnused = true;
    QString error;
};
bool mayFallback(const FallbackContext &context);
bool mayUsePrimaryCompatibility(const QString &error);
bool mayTransition(State source, State target, bool fallbackAllowed = false);
bool validSelection(const QString &text);
QString selectionError(const QString &text);
Privacy classify(const QString &text);
bool validLoopbackEndpoint(const QUrl &url);
QString skillPrompt(const QString &skill);
}
