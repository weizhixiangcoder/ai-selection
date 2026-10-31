#include "featuresettings.h"
#include "applicationinit.h"
#include "domain/contracts.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace Selection {
FeatureSettings::FeatureSettings(const FeaturePreferences &preferences, QWidget *parent) : QWidget(parent), value_(preferences)
{
    setObjectName("featureSettings");
    auto *layout = new QVBoxLayout(this);
    auto *notice = new QLabel(tr("默认菜单须选中 4 项，可调整顺序；其余技能可放入更多菜单。管理项始终保留。"), this);
    notice->setWordWrap(true);
    layout->addWidget(notice);
    auto *menusCard = new QGroupBox(tr("划词窗口菜单"), this);
    auto *menusCardLayout = new QVBoxLayout(menusCard);
    auto *menus = new QHBoxLayout;
    defaults_ = new QListWidget(this);
    defaults_->setObjectName("defaultSkills");
    defaults_->setAccessibleName(tr("默认四项菜单及顺序"));
    auto *defaultColumn = new QVBoxLayout;
    defaultColumn->addWidget(new QLabel(tr("一级菜单技能"), this));
    defaultColumn->addWidget(defaults_);
    menus->addLayout(defaultColumn);
    auto *order = new QVBoxLayout;
    for (int direction : {-1, 1}) {
        auto *button = new QPushButton(direction < 0 ? tr("上移") : tr("下移"), this);
        button->setObjectName(direction < 0 ? "moveSkillUp" : "moveSkillDown");
        order->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, direction] {
            const int row = defaults_->currentRow();
            if (row < 0 || row + direction < 0 || row + direction >= defaults_->count()) return;
            auto *item = defaults_->takeItem(row);
            defaults_->insertItem(row + direction, item);
            defaults_->setCurrentItem(item);
        });
    }
    menus->addLayout(order);
    more_ = new QListWidget(this);
    more_->setObjectName("moreSkills");
    more_->setAccessibleName(tr("更多菜单中的技能"));
    auto *moreColumn = new QVBoxLayout;
    moreColumn->addWidget(new QLabel(tr("更多菜单技能"), this));
    moreColumn->addWidget(more_);
    menus->addLayout(moreColumn);
    menusCardLayout->addLayout(menus);
    layout->addWidget(menusCard);
    defaults_->setMaximumHeight(150);
    more_->setMaximumHeight(150);

    auto *promptCard = new QGroupBox(tr("技能参数与 Prompt"), this);
    auto *promptCardLayout = new QVBoxLayout(promptCard);
    auto *form = new QFormLayout;
    target_ = new QComboBox(this);
    target_->setObjectName("translationTarget");
    target_->addItem(tr("自动：中文译英文，外文译中文"), "auto");
    target_->addItem(tr("简体中文"), "zh_CN");
    target_->addItem(tr("英语"), "en_US");
    form->addRow(tr("翻译目标语言"), target_);
    tone_ = new QComboBox(this);
    tone_->setObjectName("polishTone");
    for (const auto &entry : QList<QPair<QString, QString>>{{tr("保持原文语气"), "preserve"}, {tr("正式"), "formal"},
        {tr("简洁"), "concise"}, {tr("口语"), "casual"}, {tr("商务"), "business"}, {tr("学术"), "academic"}})
        tone_->addItem(entry.first, entry.second);
    form->addRow(tr("润色语气"), tone_);
    skill_ = new QComboBox(this);
    skill_->setObjectName("promptSkill");
    for (const auto &skill : FeaturePreferences::skills()) skill_->addItem(skillLabel(skill), skill);
    form->addRow(tr("Prompt 模板"), skill_);
    promptCardLayout->addLayout(form);
    prompt_ = new QPlainTextEdit(this);
    prompt_->setObjectName("promptTemplate");
    prompt_->setAccessibleName(tr("技能提示词模板，最多 4000 字符"));
    prompt_->setMaximumHeight(120);
    connect(skill_, &QComboBox::currentIndexChanged, this, [this] {
        storeTemplate();
        updatePrompt();
    });
    promptCardLayout->addWidget(prompt_);
    auto *reset = new QPushButton(tr("恢复当前技能的默认模板"), this);
    reset->setObjectName("resetPrompt");
    connect(reset, &QPushButton::clicked, this, [this] { prompt_->setPlainText(skillPrompt(editingSkill_)); });
    promptCardLayout->addWidget(reset);
    layout->addWidget(promptCard);

    auto *privacyCard = new QGroupBox(tr("隐私与兼容取词"), this);
    privacyCard->setObjectName("privacySettingsCard");
    auto *privacyLayout = new QVBoxLayout(privacyCard);
    uploads_ = new QCheckBox(tr("允许云端上传选区、问题及本次会话历史"), this);
    uploads_->setObjectName("cloudUploads");
    confirmation_ = new QCheckBox(tr("每次云端请求前提示确认（默认关闭）"), this);
    confirmation_->setObjectName("confirmCloud");
    sensitive_ = new QCheckBox(tr("检测到疑似密钥时禁止所有模型处理（关闭时仍禁止上传云端）"), this);
    sensitive_->setObjectName("blockSensitive");
    primaryCompatibility_ = new QCheckBox(tr("启用 PRIMARY 兼容取词（无障碍接口缺失时）"), this);
    primaryCompatibility_->setObjectName("primaryCompatibility");
    for (auto *control : {uploads_, confirmation_, sensitive_, primaryCompatibility_}) privacyLayout->addWidget(control);
    primaryCompatibilityAcknowledged_ = new QCheckBox(tr("已了解兼容取词风险，允许发送给当前本地/云端模型且不再逐次确认（取消勾选可撤回）"), this);
    primaryCompatibilityAcknowledged_->setObjectName("primaryCompatibilityAcknowledged");
    privacyLayout->addWidget(primaryCompatibilityAcknowledged_);
    connect(primaryCompatibility_, &QCheckBox::toggled, this, [this](bool enabled) {
        primaryCompatibilityAcknowledged_->setEnabled(enabled);
        if (!enabled) primaryCompatibilityAcknowledged_->setChecked(false);
    });
    auto *privacy = new QLabel(tr("已识别的密码及受保护控件始终拒绝。兼容取词无法核实控件隐私属性，请检查选区；关闭兼容取词可使用严格模式。不读取全文、不保存选区历史；模板请勿填写密钥。"), this);
    privacy->setWordWrap(true);
    privacyLayout->addWidget(privacy);
    layout->addWidget(privacyCard);

    auto *actionsCard = new QGroupBox(tr("保存划词设置"), this);
    auto *actionsLayout = new QVBoxLayout(actionsCard);
    auto *save = new QPushButton(tr("保存划词功能设置"), this);
    save->setObjectName("saveFeatureSettings");
    connect(save, &QPushButton::clicked, this, &FeatureSettings::saveRequested);
    actionsLayout->addWidget(save);
    feedback_ = new QLabel(this);
    feedback_->setObjectName("featureSettingsFeedback");
    feedback_->setWordWrap(true);
    actionsLayout->addWidget(feedback_);
    layout->addWidget(actionsCard);
    connect(defaults_, &QListWidget::itemChanged, this, &FeatureSettings::updateMoreState);
    setPreferences(preferences);
}
void FeatureSettings::showFeedback(const QString &text) { feedback_->setText(text); }
void FeatureSettings::setPreferences(const FeaturePreferences &preferences)
{
    value_ = preferences;
    const QSignalBlocker defaultsBlocker(defaults_);
    const QSignalBlocker moreBlocker(more_);
    const QSignalBlocker skillBlocker(skill_);
    const QSignalBlocker promptBlocker(prompt_);
    const QSignalBlocker targetBlocker(target_);
    const QSignalBlocker toneBlocker(tone_);
    const QSignalBlocker uploadsBlocker(uploads_);
    const QSignalBlocker confirmationBlocker(confirmation_);
    const QSignalBlocker sensitiveBlocker(sensitive_);
    const QSignalBlocker primaryBlocker(primaryCompatibility_);
    const QSignalBlocker acknowledgedBlocker(primaryCompatibilityAcknowledged_);

    defaults_->clear();
    auto ordered = value_.defaultSkills;
    for (const auto &skill : FeaturePreferences::skills()) if (!ordered.contains(skill)) ordered.append(skill);
    for (const auto &skill : ordered) {
        auto *item = new QListWidgetItem(skillLabel(skill), defaults_);
        item->setData(Qt::UserRole, skill);
        item->setCheckState(value_.defaultSkills.contains(skill) ? Qt::Checked : Qt::Unchecked);
    }
    more_->clear();
    for (const auto &skill : FeaturePreferences::skills()) {
        auto *item = new QListWidgetItem(skillLabel(skill), more_);
        item->setData(Qt::UserRole, skill);
        item->setCheckState(value_.moreSkills.contains(skill) ? Qt::Checked : Qt::Unchecked);
    }
    target_->setCurrentIndex(qMax(0, target_->findData(value_.translationTarget)));
    tone_->setCurrentIndex(qMax(0, tone_->findData(value_.polishTone)));
    uploads_->setChecked(value_.cloudUploads);
    confirmation_->setChecked(value_.confirmCloud);
    sensitive_->setChecked(value_.blockSensitive);
    primaryCompatibility_->setChecked(value_.primaryCompatibility);
    primaryCompatibilityAcknowledged_->setChecked(value_.primaryCompatibility && value_.primaryCompatibilityAcknowledged);
    primaryCompatibilityAcknowledged_->setEnabled(value_.primaryCompatibility);
    skill_->setCurrentIndex(0);
    updateMoreState();
    updatePrompt();
    feedback_->clear();
}
void FeatureSettings::setCompatibilityAcknowledged(bool acknowledged)
{
    primaryCompatibilityAcknowledged_->setChecked(primaryCompatibility_->isChecked() && acknowledged);
}
void FeatureSettings::updateMoreState()
{
    QStringList defaults;
    for (int index = 0; index < defaults_->count(); ++index)
        if (defaults_->item(index)->checkState() == Qt::Checked) defaults << defaults_->item(index)->data(Qt::UserRole).toString();
    for (int index = 0; index < more_->count(); ++index) {
        auto *item = more_->item(index);
        item->setFlags(defaults.contains(item->data(Qt::UserRole).toString())
            ? Qt::ItemIsUserCheckable : Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }
}
void FeatureSettings::updatePrompt()
{
    editingSkill_ = skill_->currentData().toString();
    prompt_->setPlainText(value_.templates.value(editingSkill_, skillPrompt(editingSkill_)));
}
void FeatureSettings::storeTemplate()
{
    const auto text = prompt_->toPlainText();
    if (text == skillPrompt(editingSkill_)) value_.templates.remove(editingSkill_);
    else value_.templates.insert(editingSkill_, text);
}
FeaturePreferences FeatureSettings::preferences()
{
    storeTemplate();
    value_.defaultSkills.clear();
    value_.moreSkills.clear();
    for (int index = 0; index < defaults_->count(); ++index) {
        const auto *item = defaults_->item(index);
        if (item->checkState() == Qt::Checked) value_.defaultSkills << item->data(Qt::UserRole).toString();
    }
    for (int index = 0; index < more_->count(); ++index) {
        const auto *item = more_->item(index);
        const auto skill = item->data(Qt::UserRole).toString();
        if (item->checkState() == Qt::Checked && !value_.defaultSkills.contains(skill)) value_.moreSkills << skill;
    }
    value_.translationTarget = target_->currentData().toString();
    value_.polishTone = tone_->currentData().toString();
    value_.cloudUploads = uploads_->isChecked();
    value_.confirmCloud = confirmation_->isChecked();
    value_.blockSensitive = sensitive_->isChecked();
    value_.primaryCompatibility = primaryCompatibility_->isChecked();
    value_.primaryCompatibilityAcknowledged = value_.primaryCompatibility && primaryCompatibilityAcknowledged_->isChecked();
    return value_;
}
}
