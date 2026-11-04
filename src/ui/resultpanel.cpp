#include "resultpanel.h"
#include "applicationinit.h"
#include <DTitlebar>
#include <QApplication>
#include <QBoxLayout>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QShowEvent>
#include <QTextBlock>
#include <QTextLayout>
#include <QToolButton>
#include <QTimer>
#include <QVBoxLayout>

namespace Selection {
namespace {
class ResultSettingsButton : public QPushButton {
public:
    using QPushButton::QPushButton;
    QSize sizeHint() const override
    {
        return QPushButton::sizeHint().expandedTo(QSize(fontMetrics().horizontalAdvance(text()) + 28,
            fontMetrics().height() + 20));
    }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void changeEvent(QEvent *event) override
    {
        QPushButton::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
            setMinimumSize(fontMetrics().horizontalAdvance(text()) + 28, fontMetrics().height() + 20);
    }
};
class ResultComboBox : public QComboBox {
public:
    using QComboBox::QComboBox;
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().color(isEnabled() ? QPalette::Active : QPalette::Disabled, QPalette::Text), 1.2));
        const QPointF center(width() - 13, height() / 2.0);
        painter.drawPolyline(QPolygonF{center + QPointF(-3, -1.5), center + QPointF(0, 1.5), center + QPointF(3, -1.5)});
    }
};
}
ResultPanel::ResultPanel(const QString &skill, const QString &selection, const FeaturePreferences &preferences)
    : Dtk::Widget::DMainWindow(nullptr)
{
    setObjectName("resultPanel");
    setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::WindowSystemMenuHint
        | Qt::WindowMinimizeButtonHint | Qt::WindowCloseButtonHint);
    setWindowTitle(tr("AI 划词 · %1").arg(skillLabel(skill)));
    setWindowRadius(20);
    setEnableSystemMove(true);
    resize(420, 560);
    setMinimumSize(400, 420);
    auto *central = new QWidget(this);
    central->setObjectName("resultSurface");
    setCentralWidget(central);
    auto *outer = new QVBoxLayout(central);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *scroll = new QScrollArea(this);
    scroll->setObjectName("resultScroll");
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->viewport()->installEventFilter(this);
    content_ = new QWidget;
    content_->setObjectName("resultBody");
    outer->addWidget(scroll, 1);
    auto *layout = new QVBoxLayout(content_);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(12);
    auto *headerWidget = new QWidget(this);
    headerWidget->setObjectName("resultHeader");
    auto *header = new QHBoxLayout(headerWidget);
    header->setContentsMargins(12, 0, 0, 0);
    header->setSpacing(8);
    heading_ = new QLabel(skillLabel(skill), headerWidget);
    heading_->setObjectName("resultHeading");
    auto headingFont = heading_->font();
    headingFont.setBold(true);
    headingFont.setPixelSize(16);
    heading_->setFont(headingFont);
    header->addWidget(heading_);
    skill_ = new ResultComboBox(this);
    skill_->setObjectName("resultSkill");
    skill_->setAccessibleName(tr("切换处理功能"));
    skill_->setToolTip(tr("基于当前原文开始新任务，不保留上一任务的问答。"));
    int skillTextWidth = 0;
    for (const auto &entry : FeaturePreferences::skills()) {
        const auto label = skillLabel(entry);
        skill_->addItem(label, entry);
        skillTextWidth = qMax(skillTextWidth, skill_->fontMetrics().horizontalAdvance(label));
    }
    skill_->setMinimumWidth(skillTextWidth + 38);
    skill_->setCurrentIndex(skill_->findData(skill));
    header->addWidget(skill_);
    header->addStretch();
    titlebar()->setObjectName("resultTitlebar");
    titlebar()->setTitle(QString());
    titlebar()->setIcon(QIcon());
    titlebar()->setMenuVisible(false);
    titlebar()->setFixedHeight(56);
    titlebar()->setCustomWidget(headerWidget, false);
    translationParameters_ = new QFrame(content_);
    translationParameters_->setObjectName("translationParameters");
    auto *parameters = new QHBoxLayout(translationParameters_);
    parameters->setContentsMargins(10, 10, 10, 10);
    parameters->setSpacing(10);
    auto *sourceColumn = new QVBoxLayout;
    sourceColumn->setSpacing(6);
    sourceColumn->addWidget(new QLabel(tr("翻译语言"), translationParameters_));
    auto *source = new QLabel(tr("自动检测"), translationParameters_);
    source->setObjectName("resultSourceLanguage");
    source->setMinimumHeight(34);
    sourceColumn->addWidget(source);
    parameters->addLayout(sourceColumn, 1);
    auto *targetColumn = new QVBoxLayout;
    targetColumn->setSpacing(6);
    auto *targetLabel = new QLabel(tr("目标翻译语言"), translationParameters_);
    targetLabel->setWordWrap(true);
    targetColumn->addWidget(targetLabel);
    target_ = new ResultComboBox(this);
    target_->setObjectName("resultTranslationTarget");
    target_->setAccessibleName(tr("翻译目标语言"));
    target_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    target_->setMinimumContentsLength(4);
    target_->setToolTip(tr("仅本次选区生效，更改后重新生成。"));
    target_->addItem(tr("自动"), "auto");
    target_->setItemData(0, tr("自动：中文译英文，外文译中文"), Qt::ToolTipRole);
    target_->addItem(tr("简体中文"), "zh_CN");
    target_->addItem(tr("英语"), "en_US");
    target_->setCurrentIndex(qMax(0, target_->findData(preferences.translationTarget)));
    target_->setMinimumHeight(34);
    targetColumn->addWidget(target_);
    parameters->addLayout(targetColumn, 1);
    layout->addWidget(translationParameters_);
    tone_ = new ResultComboBox(this);
    tone_->setObjectName("resultPolishTone");
    tone_->setAccessibleName(tr("润色语气"));
    tone_->setToolTip(tr("仅本次选区生效，更改后重新生成。"));
    for (const auto &entry : QList<QPair<QString, QString>>{{tr("保持原文语气"), "preserve"}, {tr("正式"), "formal"},
        {tr("简洁"), "concise"}, {tr("口语"), "casual"}, {tr("商务"), "business"}, {tr("学术"), "academic"}})
        tone_->addItem(entry.first, entry.second);
    tone_->setCurrentIndex(qMax(0, tone_->findData(preferences.polishTone)));
    layout->addWidget(tone_);
    auto *referenceCard = new QFrame(this);
    referenceCard->setObjectName("referenceCard");
    auto *referenceLayout = new QVBoxLayout(referenceCard);
    referenceLayout->setContentsMargins(12, 8, 10, 8);
    referenceLayout->setSpacing(4);
    auto *referenceHeader = new QHBoxLayout;
    auto *referenceLabel = new QLabel(tr("引用词"), referenceCard);
    referenceLabel->setObjectName("referenceLabel");
    referenceHeader->addWidget(referenceLabel);
    referenceHeader->addStretch();
    auto *expand = new QToolButton(referenceCard);
    expand->setObjectName("expandReference");
    expand->setText(tr("展开原文"));
    expand->setCheckable(true);
    expand->setAutoRaise(true);
    referenceHeader->addWidget(expand);
    referenceLayout->addLayout(referenceHeader);
    auto *reference = new QPlainTextEdit(referenceCard);
    reference->setObjectName("selectionReference");
    reference->setReadOnly(true);
    reference->setAccessibleName(tr("选中原文"));
    reference->setPlainText(selection);
    reference->setFrameShape(QFrame::NoFrame);
    reference->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    reference->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    reference->document()->setDocumentMargin(0);
    fitText(reference, 42, 60);
    referenceLayout->addWidget(reference);
    connect(expand, &QToolButton::toggled, this, [this, reference, expand](bool expanded) {
        fitText(reference, expanded ? 72 : 42, expanded ? 180 : 60);
        expand->setText(expanded ? tr("收起原文") : tr("展开原文"));
    });
    layout->addWidget(referenceCard);
    compatibilityNotice_ = new QLabel(tr("兼容取词：来源控件隐私未核实，请勿处理密码或敏感内容；可在划词功能设置中撤回同意或关闭兼容取词。"), this);
    compatibilityNotice_->setObjectName("compatibilityNotice");
    compatibilityNotice_->setWordWrap(true);
    compatibilityNotice_->hide();
    status_ = new QLabel(skill == "问 AI" ? tr("输入问题后发送，仅基于当前选区回答。")
        : tr("当前目标未经回写认证，仅支持复制；不保存历史。"), this);
    status_->setObjectName("resultStatus");
    status_->setWordWrap(true);
    history_ = new QPlainTextEdit(this);
    history_->setObjectName("conversationHistory");
    history_->setAccessibleName(tr("本次会话历史"));
    history_->setReadOnly(true);
    history_->setFrameShape(QFrame::NoFrame);
    history_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    history_->hide();
    layout->addWidget(history_);
    output_ = new QPlainTextEdit(this);
    output_->setObjectName("modelOutput");
    output_->setAccessibleName(tr("模型回答"));
    output_->setReadOnly(true);
    output_->setFrameShape(QFrame::NoFrame);
    auto answerFont = output_->font();
    answerFont.setPixelSize(16);
    output_->setFont(answerFont);
    output_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    output_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    output_->document()->setDocumentMargin(0);
    output_->setPlaceholderText(tr("AI 回答将在这里显示"));
    layout->addWidget(output_);
    layout->addStretch();
    auto *footerCard = new QWidget(this);
    footerCard->setObjectName("resultFooter");
    auto *footerLayout = new QVBoxLayout(footerCard);
    footerLayout->setContentsMargins(18, 10, 18, 12);
    footerLayout->setSpacing(8);
    outer->addWidget(footerCard);
    footerLayout->addWidget(compatibilityNotice_);
    footerLayout->addWidget(status_);
    actions_ = new QWidget(this);
    actions_->setObjectName("resultActions");
    actionsLayout_ = new QHBoxLayout(actions_);
    actionsLayout_->setContentsMargins(0, 0, 0, 0);
    actionsLayout_->setSpacing(6);
    copy_ = new QPushButton(tr("复制"), this);
    copy_->setObjectName("copyResult");
    copy_->setEnabled(false);
    actionsLayout_->addWidget(copy_);
    regenerate_ = new QPushButton(tr("重新生成"), this);
    regenerate_->setObjectName("regenerateResult");
    regenerate_->setEnabled(false);
    actionsLayout_->addWidget(regenerate_);
    followup_ = new QPushButton(tr("继续问 AI"), this);
    followup_->setObjectName("continueAsk");
    actionsLayout_->addWidget(followup_);
    stop_ = new QPushButton(tr("停止生成"), this);
    stop_->setObjectName("stopGeneration");
    stop_->setEnabled(false);
    actionsLayout_->addWidget(stop_);
    actionsLayout_->addStretch();
    for (auto *button : {copy_, regenerate_, followup_, stop_}) button->setMinimumHeight(36);
    footerLayout->addWidget(actions_);
    writeback_ = new QPushButton(tr("写回 / 替换（Fcitx兼容）"), this);
    writeback_->setObjectName("fcitxWriteback");
    writeback_->setToolTip(tr("需Fcitx5桥接插件和原输入框；由应用决定替换选区或插入，不保证原子替换。"));
    writeback_->hide();
    writeback_->setEnabled(false);
    footerLayout->addWidget(writeback_);
    connect(writeback_, &QPushButton::clicked, this, [this] {
        if (!busy_ && !writebackPending_ && writebackAvailable_ && !completedText_.isEmpty())
            emit writebackRequested(completedText_);
    });
    composer_ = new QWidget(this);
    composer_->setObjectName("resultComposer");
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
    suggestionsLayout_ = new QHBoxLayout;
    for (const auto &entry : QList<QPair<QString, QString>>{{tr("核心观点"), tr("这段话的核心观点是什么？")},
        {tr("举例说明"), tr("请举例说明。")}}) {
        auto *suggestion = new QPushButton(entry.first, composer_);
        suggestionsLayout_->addWidget(suggestion);
        connect(suggestion, &QPushButton::clicked, this, [this, entry] { question_->setPlainText(entry.second); question_->setFocus(); });
    }
    send_ = new QPushButton(tr("发送问题"), composer_);
    send_->setObjectName("sendQuestion");
    suggestionsLayout_->addStretch();
    suggestionsLayout_->addWidget(send_);
    composerLayout->addLayout(suggestionsLayout_);
    connect(send_, &QPushButton::clicked, this, &ResultPanel::submit);
    footerLayout->addWidget(composer_);
    composer_->setVisible(skill == "问 AI");
    auto *footer = new QHBoxLayout;
    auto *settings = new ResultSettingsButton(tr("模型设置"), this);
    settings->setObjectName("resultSettings");
    settings->setFlat(true);
    footer->addWidget(settings);
    footer->addStretch();
    footerLayout->addLayout(footer);
    connect(copy_, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(completedText_, QClipboard::Clipboard);
        status_->setText(tr("已复制到剪贴板。"));
    });
    connect(regenerate_, &QPushButton::clicked, this, &ResultPanel::regenerateRequested);
    connect(stop_, &QPushButton::clicked, this, &ResultPanel::stopRequested);
    connect(followup_, &QPushButton::clicked, this, &ResultPanel::showQuestion);
    connect(settings, &QPushButton::clicked, this, &ResultPanel::settingsRequested);
    connect(skill_, &QComboBox::currentIndexChanged, this, &ResultPanel::chooseTask);
    connect(target_, &QComboBox::currentIndexChanged, this, &ResultPanel::chooseTask);
    connect(tone_, &QComboBox::currentIndexChanged, this, &ResultPanel::chooseTask);
    scroll->setWidget(content_);
    fitTextTimer_ = new QTimer(this);
    fitTextTimer_->setSingleShot(true);
    fitTextTimer_->setInterval(40);
    connect(fitTextTimer_, &QTimer::timeout, this, [this] { fitText(output_, 96); });
    connect(output_, &QPlainTextEdit::textChanged, this, [this] { fitTextTimer_->start(); });
    connect(history_, &QPlainTextEdit::textChanged, this, [this] { fitText(history_, 32); });
    awaitingQuestion_ = skill == "问 AI";
    updateTheme();
    updateTaskControls();
    updateResponsiveLayout();
    fitContent();
    qApp->installEventFilter(this);
}
void ResultPanel::fitText(QPlainTextEdit *editor, int minimumHeight, int maximumHeight)
{
    const QSignalBlocker blocker(editor);
    if (editor == output_) {
        auto cursor = editor->textCursor();
        cursor.select(QTextCursor::Document);
        QTextBlockFormat format;
        format.setLineHeight(165, QTextBlockFormat::ProportionalHeight);
        cursor.mergeBlockFormat(format);
    }
    const int availableWidth = qMax(80, editor->viewport()->width() - 8);
    qreal textHeight = 2 * editor->document()->documentMargin() + 6;
    for (auto block = editor->document()->begin(); block.isValid(); block = block.next()) {
        QTextLayout textLayout(block.text(), editor->font());
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        textLayout.setTextOption(option);
        textLayout.beginLayout();
        int lineCount = 0;
        while (true) {
            auto line = textLayout.createLine();
            if (!line.isValid()) break;
            line.setLineWidth(availableWidth);
            ++lineCount;
        }
        textLayout.endLayout();
        textHeight += qMax(1, lineCount) * editor->fontMetrics().lineSpacing()
            * (editor == output_ ? 1.65 : 1.15);
    }
    int height = qMax(minimumHeight, qCeil(textHeight));
    if (maximumHeight > 0) height = qMin(height, maximumHeight);
    if (editor->height() != height || editor->minimumHeight() != height) editor->setFixedHeight(height);
}
void ResultPanel::updateTheme()
{
    if (updatingTheme_) return;
    updatingTheme_ = true;
    const auto background = palette().color(QPalette::Base);
    const auto foreground = palette().color(QPalette::Text);
    const bool dark = background.lightness() < 128;
    const QColor accent(dark ? "#94a5ff" : "#4d62e8");
    const auto blend = [](const QColor &base, const QColor &tint, qreal amount) {
        return QColor::fromRgbF(base.redF() * (1 - amount) + tint.redF() * amount,
            base.greenF() * (1 - amount) + tint.greenF() * amount,
            base.blueF() * (1 - amount) + tint.blueF() * amount).name();
    };
    const auto border = blend(background, foreground, 0.14);
    const auto muted = blend(background, foreground, 0.65);
    const auto card = blend(background, accent, dark ? 0.12 : 0.035);
    const auto reference = blend(background, accent, dark ? 0.16 : 0.055);
    const auto highlight = blend(background, accent, 0.55);
    setStyleSheet(QStringLiteral(
        "QWidget#resultSurface, QWidget#resultBody, QScrollArea#resultScroll { background: %1; }"
        "QWidget#resultPanel QLabel { color: %2; font-size: 12px; }"
        "QWidget#resultPanel QLabel#resultHeading { font-size: 16px; font-weight: 700; }"
        "QWidget#translationParameters { background: %3; border: 1px solid %4; border-radius: 12px; }"
        "QWidget#translationParameters QLabel { color: %5; }"
        "QWidget#translationParameters QLabel#resultSourceLanguage { background: %1; color: %2;"
        " border: 1px solid %4; border-radius: 9px; padding: 0 10px; font-weight: 600; }"
        "QFrame#referenceCard { background: %6; border: 1px solid %7; border-left: 3px solid %7; border-radius: 12px; }"
        "QWidget#resultPanel QLabel#referenceLabel { color: %8; font-weight: 600; }"
        "QWidget#resultPanel QPlainTextEdit { color: %2; background: transparent; border: none; }"
        "QWidget#resultPanel QPlainTextEdit#selectionReference { color: %5; font-size: 13px; }"
        "QWidget#resultPanel QPlainTextEdit#modelOutput { font-size: 16px; }"
        "QWidget#resultPanel QPlainTextEdit#selectionQuestion { background: %3; border: 1px solid %4;"
        " border-radius: 10px; padding: 6px; }"
        "QWidget#resultFooter { background: %1; border-top: 1px solid %4; }"
        "QWidget#resultPanel QLabel#resultStatus, QWidget#resultPanel QLabel#compatibilityNotice { color: %5; font-size: 11px; }"
        "QWidget#resultPanel QPushButton { background: %1; color: %2; border: 1px solid %4;"
        " border-radius: 10px; padding: 6px 10px; font-size: 12px; }"
        "QWidget#resultPanel QPushButton:hover { background: %3; border-color: %7; }"
        "QWidget#resultPanel QPushButton:disabled { color: %5; background: %3; }"
        "QWidget#resultPanel QPushButton#copyResult:enabled, QWidget#resultPanel QPushButton#sendQuestion:enabled {"
        " color: white; border: none; background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 #596bff,stop:1 #783bf4); }"
        "QWidget#resultPanel QToolButton { color: %8; border: none; background: transparent; font-size: 11px; }"
        "QWidget#resultPanel QComboBox { color: %2; background: %1; border: 1px solid %4; border-radius: 9px;"
        " padding: 4px 10px; font-size: 12px; }"
        "QWidget#resultPanel QComboBox#resultSkill { color: %8; font-weight: 600; }"
        "QWidget#resultPanel QComboBox:disabled { color: %5; }"
        "QWidget#resultPanel QComboBox::drop-down { border: none; width: 22px; }"
        "QWidget#resultPanel QComboBox::down-arrow { image: none; }"
        "QWidget#resultPanel QComboBox QAbstractItemView { color: %2; background: %1; selection-background-color: %7; }"
        "QScrollBar:vertical { width: 6px; background: transparent; margin: 2px 0; }"
        "QScrollBar::handle:vertical { background: %4; border-radius: 3px; min-height: 24px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }")
        .arg(background.name(), foreground.name(), card, border, muted, reference, highlight, accent.name()));
    if (auto *settings = findChild<QPushButton *>("resultSettings")) {
        settings->setStyleSheet(QStringLiteral(
            "QPushButton#resultSettings { color: %1; background: transparent; border: none;"
            " outline: none; border-radius: 6px; padding: 6px 10px; }"
            "QPushButton#resultSettings:focus { color: %2; background: %3; border: none; outline: none; }"
            "QPushButton#resultSettings:hover { color: %2; background: %3; border: none; }"
            "QPushButton#resultSettings:pressed { color: %2; background: %4; border: none; }")
            .arg(muted, accent.name(), card, reference));
    }
    updatingTheme_ = false;
}
void ResultPanel::showEvent(QShowEvent *event)
{
    Dtk::Widget::DMainWindow::showEvent(event);
    skipTaskbarAndPager(this);
    QTimer::singleShot(0, this, [this] {
        if (isVisible()) skipTaskbarAndPager(this);
    });
}
void ResultPanel::fitContent()
{
    content_->layout()->activate();
    auto desired = size().expandedTo(minimumSizeHint());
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
    followup_->setEnabled(enabled);
    heading_->setText(skillLabel(skill()));
    translationParameters_->setVisible(skill() == "翻译");
    target_->setVisible(skill() == "翻译");
    tone_->setVisible(skill() == "润色");
    output_->setVisible(!awaitingQuestion_);
    actions_->setVisible(!awaitingQuestion_);
    stop_->setVisible(busy_);
    regenerate_->setVisible(!busy_);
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
    if (busy_ || writebackPending_) return;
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
    fitText(output_, 96);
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
    if (object == this && event->type() == QEvent::PaletteChange) updateTheme();
    if (object == this && event->type() == QEvent::Resize) updateResponsiveLayout();
    if (event->type() == QEvent::Resize && object->objectName() == "qt_scrollarea_viewport") {
        auto *scroll = findChild<QScrollArea *>("resultScroll");
        if (scroll && object == scroll->viewport()) QTimer::singleShot(0, this, [this] {
            fitText(output_, 96);
            fitText(history_, 32);
            auto *reference = findChild<QPlainTextEdit *>("selectionReference");
            auto *expand = findChild<QToolButton *>("expandReference");
            fitText(reference, 42, expand->isChecked() ? 0 : 60);
        });
    }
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
    return Dtk::Widget::DMainWindow::eventFilter(object, event);
}

void ResultPanel::updateResponsiveLayout()
{
    const bool compact = width() < 420;
    if (actionsLayout_) {
        actionsLayout_->setDirection(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    }
    if (suggestionsLayout_) {
        suggestionsLayout_->setDirection(compact ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
        suggestionsLayout_->setAlignment(send_, Qt::AlignRight);
    }
}
}
