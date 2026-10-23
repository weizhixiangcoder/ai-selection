#include "resultpanel.h"
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace Selection {
ResultPanel::ResultPanel(const QString &skill, const QString &selection)
    : QWidget(nullptr, Qt::Tool)
{
    setObjectName("resultPanel");
    setWindowTitle(QStringLiteral("AI 划词 · %1").arg(skill));
    resize(600, 640);
    auto *layout = new QVBoxLayout(this);
    title_ = new QLabel(skill, this);
    title_->setObjectName("resultTitle");
    layout->addWidget(title_);
    auto *reference = new QPlainTextEdit(this);
    reference->setObjectName("selectionReference");
    reference->setReadOnly(true);
    reference->setAccessibleName(QStringLiteral("选中原文"));
    reference->setPlainText(selection);
    reference->setMaximumHeight(100);
    layout->addWidget(reference);
    status_ = new QLabel(QStringLiteral("当前目标未经回写认证，仅支持复制；不保存历史。"), this);
    status_->setObjectName("resultStatus");
    status_->setWordWrap(true);
    layout->addWidget(status_);
    history_ = new QPlainTextEdit(this);
    history_->setObjectName("conversationHistory");
    history_->setAccessibleName(QStringLiteral("本次会话历史"));
    history_->setReadOnly(true);
    history_->setMaximumHeight(140);
    history_->hide();
    layout->addWidget(history_);
    output_ = new QPlainTextEdit(this);
    output_->setObjectName("modelOutput");
    output_->setAccessibleName(QStringLiteral("模型回答"));
    output_->setReadOnly(true);
    layout->addWidget(output_);
    auto *actions = new QHBoxLayout;
    copy_ = new QPushButton(QStringLiteral("复制"), this);
    copy_->setObjectName("copyResult");
    copy_->setEnabled(false);
    actions->addWidget(copy_);
    regenerate_ = new QPushButton(QStringLiteral("重新生成"), this);
    regenerate_->setObjectName("regenerateResult");
    regenerate_->setEnabled(false);
    actions->addWidget(regenerate_);
    auto *followup = new QPushButton(QStringLiteral("继续问 AI"), this);
    followup->setObjectName("continueAsk");
    actions->addWidget(followup);
    stop_ = new QPushButton(QStringLiteral("停止生成"), this);
    stop_->setObjectName("stopGeneration");
    stop_->setEnabled(false);
    actions->addWidget(stop_);
    layout->addLayout(actions);
    composer_ = new QWidget(this);
    auto *composerLayout = new QVBoxLayout(composer_);
    composerLayout->setContentsMargins(0, 0, 0, 0);
    question_ = new QPlainTextEdit(composer_);
    question_->setObjectName("selectionQuestion");
    question_->setAccessibleName(QStringLiteral("选区问题"));
    question_->setPlaceholderText(QStringLiteral("基于上方选区提问，Ctrl+Enter 发送；最多 2000 字符"));
    question_->setMaximumHeight(90);
    question_->installEventFilter(this);
    composerLayout->addWidget(question_);
    auto *suggestions = new QHBoxLayout;
    for (const auto &text : {QStringLiteral("这段话的核心观点是什么？"), QStringLiteral("请举例说明。")}) {
        auto *suggestion = new QPushButton(text, composer_);
        suggestions->addWidget(suggestion);
        connect(suggestion, &QPushButton::clicked, this, [this, text] { question_->setPlainText(text); question_->setFocus(); });
    }
    composerLayout->addLayout(suggestions);
    send_ = new QPushButton(QStringLiteral("发送问题"), composer_);
    send_->setObjectName("sendQuestion");
    composerLayout->addWidget(send_);
    connect(send_, &QPushButton::clicked, this, &ResultPanel::submit);
    layout->addWidget(composer_);
    composer_->setVisible(skill == "问 AI");
    auto *footer = new QHBoxLayout;
    auto *settings = new QPushButton(QStringLiteral("模型设置"), this);
    settings->setObjectName("resultSettings");
    auto *close = new QPushButton(QStringLiteral("关闭"), this);
    footer->addWidget(settings);
    footer->addStretch();
    footer->addWidget(close);
    layout->addLayout(footer);
    connect(copy_, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(completedText_, QClipboard::Clipboard); });
    connect(regenerate_, &QPushButton::clicked, this, &ResultPanel::regenerateRequested);
    connect(stop_, &QPushButton::clicked, this, &ResultPanel::stopRequested);
    connect(followup, &QPushButton::clicked, this, &ResultPanel::showQuestion);
    connect(settings, &QPushButton::clicked, this, &ResultPanel::settingsRequested);
    connect(close, &QPushButton::clicked, this, &ResultPanel::dismissRequested);
    qApp->installEventFilter(this);
}
void ResultPanel::showQuestion()
{
    composer_->show();
    question_->setFocus();
}
void ResultPanel::submit()
{
    if (busy_) return;
    const auto question = question_->toPlainText();
    if (question.trimmed().isEmpty()) { status_->setText(QStringLiteral("请输入关于当前选区的问题。")); return; }
    if (question.toUcs4().size() > 2000) { status_->setText(QStringLiteral("问题不能超过 2000 字符。")); return; }
    emit questionRequested(question);
}
void ResultPanel::begin(const QString &history, const QString &status, const QString &skill)
{
    if (!skill.isEmpty()) {
        title_->setText(skill);
        setWindowTitle(QStringLiteral("AI 划词 · %1").arg(skill));
    }
    busy_ = true;
    completedText_.clear();
    history_->setPlainText(history);
    history_->setVisible(!history.isEmpty());
    output_->clear();
    question_->clear();
    status_->setText(status);
    copy_->setEnabled(false);
    regenerate_->setText(QStringLiteral("重新生成"));
    regenerate_->setEnabled(false);
    send_->setEnabled(false);
    stop_->setEnabled(true);
}
void ResultPanel::updateText(const QString &text) { output_->setPlainText(text); }
void ResultPanel::finish(const QString &text, const QString &status)
{
    busy_ = false;
    completedText_ = text;
    output_->setPlainText(text);
    status_->setText(status + QStringLiteral(" · 未认证目标仅复制"));
    copy_->show();
    copy_->setEnabled(true);
    regenerate_->setText(QStringLiteral("重新生成"));
    regenerate_->setEnabled(true);
    send_->setEnabled(true);
    stop_->setEnabled(false);
}
void ResultPanel::fail(const QString &status, bool canRegenerate)
{
    busy_ = false;
    completedText_.clear();
    status_->setText(status);
    copy_->setEnabled(false);
    copy_->hide();
    regenerate_->setText(QStringLiteral("重试"));
    regenerate_->setEnabled(canRegenerate);
    send_->setEnabled(true);
    stop_->setEnabled(false);
}
bool ResultPanel::eventFilter(QObject *object, QEvent *event)
{
    const auto *widget = qobject_cast<QWidget *>(object);
    const bool inside = widget && (widget == this || isAncestorOf(widget));
    if (inside && event->type() == QEvent::Close && object == this) {
        event->ignore();
        emit dismissRequested();
        return true;
    }
    if (inside && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) { emit dismissRequested(); return true; }
        if (object == question_ && (key->modifiers() & Qt::ControlModifier)
            && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)) { submit(); return true; }
    }
    return QWidget::eventFilter(object, event);
}
}
