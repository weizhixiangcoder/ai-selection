#include "resultpanel.h"
#include "applicationinit.h"
#include <DFrame>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

namespace Selection {
ResultPanel::ResultPanel(const QString &skill, const QString &selection, const FeaturePreferences &preferences)
    : QWidget(nullptr, Qt::Window)
{
    setObjectName("resultPanel");
    setWindowTitle(tr("AI 划词 · %1").arg(skillLabel(skill)));
    resize(460, 560);
    setMinimumSize(400, 420);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *scroll = new QScrollArea(this);
    scroll->setObjectName("resultScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    content_ = new QWidget;
    outer->addWidget(scroll);
    auto *layout = new QVBoxLayout(content_);
    layout->setContentsMargins(16, 14, 16, 14);
    layout->setSpacing(10);
    auto *header = new QHBoxLayout;
    auto *heading = new QLabel(tr("AI 划词"), this);
    auto headingFont = heading->font();
    headingFont.setBold(true);
    headingFont.setPointSizeF(headingFont.pointSizeF() + 2);
    heading->setFont(headingFont);
    header->addWidget(heading);
    header->addStretch();
    skill_ = new QComboBox(this);
    skill_->setObjectName("resultSkill");
    skill_->setAccessibleName(tr("切换处理功能"));
    skill_->setToolTip(tr("基于当前原文开始新任务，不保留上一任务的问答。"));
    int skillTextWidth = 0;
    for (const auto &entry : FeaturePreferences::skills()) {
        const auto label = skillLabel(entry);
        skill_->addItem(label, entry);
        skillTextWidth = qMax(skillTextWidth, skill_->fontMetrics().horizontalAdvance(label));
    }
    skill_->setMinimumWidth(skillTextWidth + 64);
    skill_->setCurrentIndex(skill_->findData(skill));
    header->addWidget(skill_);
    layout->addLayout(header);
    target_ = new QComboBox(this);
    target_->setObjectName("resultTranslationTarget");
    target_->setAccessibleName(tr("翻译目标语言"));
    target_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    target_->setMinimumContentsLength(18);
    target_->setToolTip(tr("仅本次选区生效，更改后重新生成。"));
    target_->addItem(tr("自动：中文译英文，外文译中文"), "auto");
    target_->addItem(tr("简体中文"), "zh_CN");
    target_->addItem(tr("英语"), "en_US");
    target_->setCurrentIndex(qMax(0, target_->findData(preferences.translationTarget)));
    layout->addWidget(target_);
    tone_ = new QComboBox(this);
    tone_->setObjectName("resultPolishTone");
    tone_->setAccessibleName(tr("润色语气"));
    tone_->setToolTip(tr("仅本次选区生效，更改后重新生成。"));
    for (const auto &entry : QList<QPair<QString, QString>>{{tr("保持原文语气"), "preserve"}, {tr("正式"), "formal"},
        {tr("简洁"), "concise"}, {tr("口语"), "casual"}, {tr("商务"), "business"}, {tr("学术"), "academic"}})
        tone_->addItem(entry.first, entry.second);
    tone_->setCurrentIndex(qMax(0, tone_->findData(preferences.polishTone)));
    layout->addWidget(tone_);
    auto *referenceCard = new Dtk::Widget::DFrame(this);
    referenceCard->setObjectName("referenceCard");
    referenceCard->setFrameRounded(true);
    referenceCard->setBackgroundRole(Dtk::Gui::DPalette::ItemBackground);
    referenceCard->setAutoFillBackground(true);
    auto *referenceLayout = new QVBoxLayout(referenceCard);
    referenceLayout->setContentsMargins(10, 8, 10, 8);
    auto *referenceHeader = new QHBoxLayout;
    referenceHeader->addWidget(new QLabel(tr("原文引用"), referenceCard));
    referenceHeader->addStretch();
    auto *expand = new QToolButton(referenceCard);
    expand->setObjectName("expandReference");
    expand->setText(tr("展开原文"));
    expand->setCheckable(true);
    referenceHeader->addWidget(expand);
    referenceLayout->addLayout(referenceHeader);
    auto *reference = new QPlainTextEdit(referenceCard);
    reference->setObjectName("selectionReference");
    reference->setReadOnly(true);
    reference->setAccessibleName(tr("选中原文"));
    reference->setPlainText(selection);
    reference->setFrameShape(QFrame::NoFrame);
    reference->setBackgroundRole(QPalette::AlternateBase);
    reference->viewport()->setBackgroundRole(QPalette::AlternateBase);
    reference->setMaximumHeight(72);
    referenceLayout->addWidget(reference);
    connect(expand, &QToolButton::toggled, this, [reference, expand](bool expanded) {
        reference->setMaximumHeight(expanded ? 180 : 72);
        expand->setText(expanded ? tr("收起原文") : tr("展开原文"));
    });
    layout->addWidget(referenceCard);
    compatibilityNotice_ = new QLabel(tr("兼容取词：来源控件隐私未核实，请勿处理密码或敏感内容；可在划词功能设置中撤回同意或关闭兼容取词。"), this);
    compatibilityNotice_->setObjectName("compatibilityNotice");
    compatibilityNotice_->setWordWrap(true);
    compatibilityNotice_->hide();
    layout->addWidget(compatibilityNotice_);
    status_ = new QLabel(skill == "问 AI" ? tr("输入问题后发送，仅基于当前选区回答。")
        : tr("当前目标未经回写认证，仅支持复制；不保存历史。"), this);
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
    output_->setFrameShape(QFrame::NoFrame);
    output_->setPlaceholderText(tr("AI 回答将在这里显示"));
    layout->addWidget(output_, 1);
    actions_ = new QWidget(this);
    auto *actions = new QGridLayout(actions_);
    actions->setContentsMargins(0, 0, 0, 0);
    copy_ = new QPushButton(tr("复制"), this);
    copy_->setObjectName("copyResult");
    copy_->setEnabled(false);
    actions->addWidget(copy_, 0, 0);
    regenerate_ = new QPushButton(tr("重新生成"), this);
    regenerate_->setObjectName("regenerateResult");
    regenerate_->setEnabled(false);
    actions->addWidget(regenerate_, 0, 1);
    auto *followup = new QPushButton(tr("继续问 AI"), this);
    followup->setObjectName("continueAsk");
    actions->addWidget(followup, 1, 0);
    stop_ = new QPushButton(tr("停止生成"), this);
    stop_->setObjectName("stopGeneration");
    stop_->setEnabled(false);
    actions->addWidget(stop_, 1, 1);
    layout->addWidget(actions_);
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
    question_->setMinimumHeight(68);
    question_->installEventFilter(this);
    composerLayout->addWidget(question_);
    auto *suggestions = new QHBoxLayout;
    for (const auto &entry : QList<QPair<QString, QString>>{{tr("核心观点"), tr("这段话的核心观点是什么？")},
        {tr("举例说明"), tr("请举例说明。")}}) {
        auto *suggestion = new QPushButton(entry.first, composer_);
        suggestions->addWidget(suggestion);
        connect(suggestion, &QPushButton::clicked, this, [this, entry] { question_->setPlainText(entry.second); question_->setFocus(); });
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
    connect(copy_, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(completedText_, QClipboard::Clipboard);
        status_->setText(tr("已复制到剪贴板。"));
    });
    connect(regenerate_, &QPushButton::clicked, this, &ResultPanel::regenerateRequested);
    connect(stop_, &QPushButton::clicked, this, &ResultPanel::stopRequested);
    connect(followup, &QPushButton::clicked, this, &ResultPanel::showQuestion);
    connect(settings, &QPushButton::clicked, this, &ResultPanel::settingsRequested);
    connect(close, &QPushButton::clicked, this, &ResultPanel::dismissRequested);
    connect(skill_, &QComboBox::currentIndexChanged, this, &ResultPanel::chooseTask);
    connect(target_, &QComboBox::currentIndexChanged, this, &ResultPanel::chooseTask);
    connect(tone_, &QComboBox::currentIndexChanged, this, &ResultPanel::chooseTask);
    scroll->setWidget(content_);
    awaitingQuestion_ = skill == "问 AI";
    updateTaskControls();
    fitContent();
    qApp->installEventFilter(this);
}
void ResultPanel::fitContent()
{
    content_->layout()->activate();
    auto desired = size().expandedTo(content_->minimumSizeHint());
    const auto bounds = screen()->availableGeometry();
    desired.setWidth(qMin(desired.width(), qMax(minimumWidth(), bounds.width() - 32)));
    desired.setHeight(qMin(desired.height(), qMax(minimumHeight(), bounds.height() - 64)));
    resize(desired);
    if (isVisible()) move(qBound(bounds.left(), x(), qMax(bounds.left(), bounds.right() - width() + 1)),
        qBound(bounds.top(), y(), qMax(bounds.top(), bounds.bottom() - height() + 1)));
}
QString ResultPanel::skill() const { return skill_->currentData().toString(); }
QString ResultPanel::translationTarget() const { return target_->currentData().toString(); }
QString ResultPanel::polishTone() const { return tone_->currentData().toString(); }
void ResultPanel::updateTaskControls()
{
    const bool enabled = !busy_ && !writebackPending_;
    for (auto *control : {skill_, target_, tone_}) control->setEnabled(enabled);
    target_->setVisible(skill() == "翻译");
    tone_->setVisible(skill() == "润色");
    output_->setVisible(!awaitingQuestion_);
    actions_->setVisible(!awaitingQuestion_);
}
void ResultPanel::chooseTask()
{
    if (busy_ || writebackPending_) return;
    completedText_.clear();
    output_->clear();
    history_->clear();
    history_->hide();
    question_->clear();
    copy_->setEnabled(false);
    regenerate_->setEnabled(false);
    writeback_->setEnabled(false);
    composer_->setVisible(skill() == "问 AI");
    awaitingQuestion_ = skill() == "问 AI";
    setWindowTitle(tr("AI 划词 · %1").arg(skillLabel(skill())));
    status_->setText(skill() == "问 AI" ? tr("输入问题后发送，仅基于当前选区回答。") : tr("正在准备新任务…"));
    updateTaskControls();
    fitContent();
    if (skill() == "问 AI") question_->setFocus();
    emit taskRequested(skill());
}
void ResultPanel::showQuestion()
{
    composer_->show();
    fitContent();
    question_->setFocus();
}
void ResultPanel::submit()
{
    if (busy_ || writebackPending_) return;
    const auto question = question_->toPlainText();
    if (question.trimmed().isEmpty()) { status_->setText(tr("请输入关于当前选区的问题。")); return; }
    if (question.toUcs4().size() > 2000) { status_->setText(tr("问题不能超过 2000 字符。")); return; }
    emit questionRequested(question);
}
void ResultPanel::begin(const QString &history, const QString &status, const QString &skill)
{
    if (!skill.isEmpty()) {
        const QSignalBlocker blocker(skill_);
        skill_->setCurrentIndex(skill_->findData(skill));
        setWindowTitle(tr("AI 划词 · %1").arg(skillLabel(skill)));
    }
    busy_ = true;
    awaitingQuestion_ = false;
    updateTaskControls();
    writeback_->setEnabled(false);
    completedText_.clear();
    history_->setPlainText(history);
    history_->setVisible(!history.isEmpty());
    fitContent();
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
    awaitingQuestion_ = false;
    updateTaskControls();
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
    awaitingQuestion_ = false;
    updateTaskControls();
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
    fitContent();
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
    updateTaskControls();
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
