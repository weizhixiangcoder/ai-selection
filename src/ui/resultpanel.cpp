#include "resultpanel.h"
#include "applicationinit.h"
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
    : QWidget(nullptr, Qt::Window)
{
    setObjectName("resultPanel");
    setWindowTitle(tr("AI 划词 · %1").arg(skillLabel(skill)));
    resize(600, 640);
    auto *layout = new QVBoxLayout(this);
    title_ = new QLabel(skillLabel(skill), this);
    title_->setObjectName("resultTitle");
    layout->addWidget(title_);
    auto *reference = new QPlainTextEdit(this);
    reference->setObjectName("selectionReference");
    reference->setReadOnly(true);
    reference->setAccessibleName(tr("选中原文"));
    reference->setPlainText(selection);
    reference->setMaximumHeight(100);
    layout->addWidget(reference);
    compatibilityNotice_ = new QLabel(tr("兼容取词：来源控件隐私未核实，请勿处理密码或敏感内容；可在划词功能设置中撤回同意或关闭兼容取词。"), this);
    compatibilityNotice_->setObjectName("compatibilityNotice");
    compatibilityNotice_->setWordWrap(true);
    compatibilityNotice_->hide();
    layout->addWidget(compatibilityNotice_);
    status_ = new QLabel(tr("当前目标未经回写认证，仅支持复制；不保存历史。"), this);
    status_->setObjectName("resultStatus");
    status_->setWordWrap(true);
    layout->addWidget(status_);
    history_ = new QPlainTextEdit(this);
    history_->setObjectName("conversationHistory");
    history_->setAccessibleName(tr("本次会话历史"));
    history_->setReadOnly(true);
    history_->setMaximumHeight(140);
    history_->hide();
    layout->addWidget(history_);
    output_ = new QPlainTextEdit(this);
    output_->setObjectName("modelOutput");
    output_->setAccessibleName(tr("模型回答"));
    output_->setReadOnly(true);
    layout->addWidget(output_);
    auto *actions = new QHBoxLayout;
    copy_ = new QPushButton(tr("复制"), this);
    copy_->setObjectName("copyResult");
    copy_->setEnabled(false);
    actions->addWidget(copy_);
    regenerate_ = new QPushButton(tr("重新生成"), this);
    regenerate_->setObjectName("regenerateResult");
    regenerate_->setEnabled(false);
    actions->addWidget(regenerate_);
    auto *followup = new QPushButton(tr("继续问 AI"), this);
    followup->setObjectName("continueAsk");
    actions->addWidget(followup);
    stop_ = new QPushButton(tr("停止生成"), this);
    stop_->setObjectName("stopGeneration");
    stop_->setEnabled(false);
    actions->addWidget(stop_);
    layout->addLayout(actions);
    writeback_ = new QPushButton(tr("写回 / 替换（Fcitx兼容）"), this);
    writeback_->setObjectName("fcitxWriteback");
    writeback_->setToolTip(tr("需Fcitx5桥接插件和原输入框；由应用决定替换选区或插入，不保证原子替换。"));
    writeback_->hide();
    writeback_->setEnabled(false);
    layout->addWidget(writeback_);
    connect(writeback_, &QPushButton::clicked, this, [this] {
        if (!busy_ && !writebackPending_ && writebackAvailable_ && !completedText_.isEmpty())
            emit writebackRequested(completedText_);
    });
    composer_ = new QWidget(this);
    auto *composerLayout = new QVBoxLayout(composer_);
    composerLayout->setContentsMargins(0, 0, 0, 0);
    question_ = new QPlainTextEdit(composer_);
    question_->setObjectName("selectionQuestion");
    question_->setAccessibleName(tr("选区问题"));
    question_->setPlaceholderText(tr("基于上方选区提问，Ctrl+Enter 发送；最多 2000 字符"));
    question_->setMaximumHeight(90);
    question_->installEventFilter(this);
    composerLayout->addWidget(question_);
    auto *suggestions = new QHBoxLayout;
    for (const auto &text : {tr("这段话的核心观点是什么？"), tr("请举例说明。")}) {
        auto *suggestion = new QPushButton(text, composer_);
        suggestions->addWidget(suggestion);
        connect(suggestion, &QPushButton::clicked, this, [this, text] { question_->setPlainText(text); question_->setFocus(); });
    }
    composerLayout->addLayout(suggestions);
    send_ = new QPushButton(tr("发送问题"), composer_);
    send_->setObjectName("sendQuestion");
    composerLayout->addWidget(send_);
    connect(send_, &QPushButton::clicked, this, &ResultPanel::submit);
    layout->addWidget(composer_);
    composer_->setVisible(skill == "问 AI");
    auto *footer = new QHBoxLayout;
    auto *settings = new QPushButton(tr("模型设置"), this);
    settings->setObjectName("resultSettings");
    auto *close = new QPushButton(tr("关闭"), this);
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
    if (question.trimmed().isEmpty()) { status_->setText(tr("请输入关于当前选区的问题。")); return; }
    if (question.toUcs4().size() > 2000) { status_->setText(tr("问题不能超过 2000 字符。")); return; }
    emit questionRequested(question);
}
void ResultPanel::begin(const QString &history, const QString &status, const QString &skill)
{
    if (!skill.isEmpty()) {
        title_->setText(skillLabel(skill));
        setWindowTitle(tr("AI 划词 · %1").arg(skillLabel(skill)));
    }
    busy_ = true;
    writeback_->setEnabled(false);
    completedText_.clear();
    history_->setPlainText(history);
    history_->setVisible(!history.isEmpty());
    output_->clear();
    question_->clear();
    status_->setText(status);
    copy_->setEnabled(false);
    regenerate_->setText(tr("重新生成"));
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
    status_->setText(status + (writebackAvailable_ ? tr(" · 可使用Fcitx兼容写回") : tr(" · 未认证目标仅复制")));
    writeback_->setEnabled(writebackAvailable_ && !writebackPending_ && !text.isEmpty());
    copy_->show();
    copy_->setEnabled(true);
    regenerate_->setText(tr("重新生成"));
    regenerate_->setEnabled(true);
    send_->setEnabled(true);
    stop_->setEnabled(false);
}
void ResultPanel::fail(const QString &status, bool canRegenerate)
{
    busy_ = false;
    completedText_.clear();
    writeback_->setEnabled(false);
    status_->setText(status);
    copy_->setEnabled(false);
    copy_->hide();
    regenerate_->setText(tr("重试"));
    regenerate_->setEnabled(canRegenerate);
    send_->setEnabled(true);
    stop_->setEnabled(false);
}
void ResultPanel::setCompatibilityNotice(bool visible)
{
    compatibilityNotice_->setVisible(visible);
}
void ResultPanel::setWritebackAvailable(bool available)
{
    writebackAvailable_ = available;
    writeback_->setVisible(available);
    writeback_->setEnabled(available && !busy_ && !writebackPending_ && !completedText_.isEmpty());
}
void ResultPanel::setWritebackPending(bool pending)
{
    writebackPending_ = pending;
    writeback_->setEnabled(!pending && writebackAvailable_ && !busy_ && !completedText_.isEmpty());
    regenerate_->setEnabled(!pending && !busy_ && !completedText_.isEmpty());
    send_->setEnabled(!pending && !busy_);
    if (pending) status_->setText(tr("正在恢复原输入框并提交，请勿切换应用…"));
}
void ResultPanel::writebackFinished(const QString &status)
{
    setWritebackAvailable(false);
    setWritebackPending(false);
    status_->setText(status);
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
