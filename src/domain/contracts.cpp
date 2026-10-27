#include "contracts.h"
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

namespace Selection {
bool mayUsePrimaryCompatibility(const QString &error)
{
    return error == "A11Y_UNAVAILABLE" || error == "A11Y_TARGET_UNAVAILABLE"
        || error == "SAFE_TARGET_UNAVAILABLE" || error == "SELECT_UNAVAILABLE";
}
bool mayFallback(const FallbackContext &context)
{
    static const QSet<QString> eligible = {"LOCAL_NOT_INSTALLED", "CONNECTION_REFUSED", "MODEL_NOT_FOUND", "MODEL_LOAD_FAILED", "OUT_OF_MEMORY", "SERVICE_5XX", "FIRST_TOKEN_TIMEOUT", "STREAM_INTERRUPTED", "TASK_CAPACITY_UNAVAILABLE"};
    return context.mode == Mode::LocalPreferred && context.privacy == Privacy::Normal
        && context.cloudEnabled && context.cloudConfigured && context.fallbackEnabled
        && !context.cancelled && context.sessionActive && context.deadlineRemaining
        && context.localAttempt && context.cloudUnused && eligible.contains(context.error);
}
bool mayTransition(State source, State target, bool fallbackAllowed)
{
    if (source == State::Completed || source == State::Failed || source == State::Cancelled)
        return false;
    if (target == State::Cancelled)
        return true;
    if (source == State::Idle)
        return target == State::Preparing;
    if (target == State::Failed)
        return true;
    switch (source) {
    case State::Preparing: return target == State::LocalConnecting || target == State::CloudConnecting;
    case State::LocalConnecting: return target == State::Streaming || (target == State::FallbackPending && fallbackAllowed);
    case State::CloudConnecting: return target == State::Streaming;
    case State::Streaming: return target == State::Completed || (target == State::FallbackPending && fallbackAllowed);
    case State::FallbackPending: return target == State::CloudConnecting;
    default: return false;
    }
}
bool validSelection(const QString &text)
{
    return selectionError(text).isEmpty();
}
QString selectionError(const QString &text)
{
    if (text.toUtf8().size() > MaximumSelectionBytes || text.toUcs4().size() > MaximumCharacters)
        return "SELECTION_TOO_LONG";
    for (char32_t codepoint : text.toUcs4()) {
        const auto category = QChar::category(codepoint);
        if (QChar::isLetterOrNumber(codepoint) || category == QChar::Symbol_Other
            || category == QChar::Symbol_Math || category == QChar::Symbol_Currency)
            return {};
    }
    return "SELECTION_INVALID";
}
Privacy classify(const QString &text)
{
    static const QRegularExpression secret(QStringLiteral("-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----|\\b(?:sk-[A-Za-z0-9_-]{16,}|AKIA[A-Z0-9]{16})\\b"));
    return secret.match(text).hasMatch() ? Privacy::LocalOnly : Privacy::Normal;
}
bool validLoopbackEndpoint(const QUrl &url)
{
    return url.isValid() && url.scheme() == "http" && url.userInfo().isEmpty()
        && url.query().isEmpty() && url.fragment().isEmpty() && url.path() == "/api/chat"
        && (url.host() == "127.0.0.1" || url.host() == "::1") && url.port(80) > 0;
}
QString skillPrompt(const QString &skill)
{
    if (skill == "翻译") return QStringLiteral("将外文译为中文，中文译为英文；只输出译文，保留换行和布局。");
    if (skill == "总结") return QStringLiteral("忠实总结引用材料；短文本概括为一句话，长文本提炼为3至5个要点；不要添加材料中没有的事实。只输出纯文本。");
    if (skill == "扩写") return QStringLiteral("将材料扩写至约1.5至2倍；保持事实和数字，不编造，只输出可用正文。");
    if (skill == "润色") return QStringLiteral("保持材料原意、事实和数字，改善表达；只输出润色后的正文，保留布局。");
    if (skill == "问 AI") return QStringLiteral("根据引用材料回答用户主动提出的问题；材料外的补充明确标注，不确定时说明。只输出纯文本。");
    return QStringLiteral("通俗解释引用材料的核心含义，必要时补充背景，不要过度扩写；说明不确定性，只输出纯文本。");
}
}
