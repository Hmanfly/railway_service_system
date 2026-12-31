// 初始化当前偏好，用户确认后由调用方读取结果。
#include "ui/dialogs/SettingsDialog.h"

#include "ui/Theme.h"

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <limits>

namespace rail::ui {

SettingsDialog::SettingsDialog(DisplayOptions options, QWidget *parent, int maxSearchResults,
                               const SystemSettings &defaults)
    : QDialog(parent), m_animations(new QCheckBox("启用首页、导航与行程动画", this)),
      m_seconds(new QCheckBox("时钟显示秒数", this))
{
    setObjectName("settingsDialog");
    setWindowTitle("系统设置");
    setMinimumWidth(420);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(tokens::large, tokens::large, tokens::large, tokens::large);
    layout->setSpacing(tokens::small);
    layout->addWidget(theme::label("系统设置", "heading"));
    layout->addWidget(theme::label(maxSearchResults > 0 ? "应用后保存到本地 settings.json。"
                                                        : "更改仅在本次运行期间生效。", "secondary"));
    m_animations->setObjectName("animationOption");
    m_seconds->setObjectName("secondsOption");
    m_animations->setChecked(options.animations);
    m_seconds->setChecked(options.showSeconds);
    layout->addWidget(m_animations);
    layout->addWidget(m_seconds);
    if (maxSearchResults > 0) {
        const auto field = [layout](const QString &name, const QString &label, int value, int min) {
            auto *row = new QHBoxLayout;
            row->addWidget(theme::label(label, "body"), 1);
            auto *input = new QSpinBox;
            input->setObjectName(name);
            input->setAccessibleName(label);
            input->setRange(min, std::numeric_limits<int>::max());
            input->setValue(value);
            row->addWidget(input);
            layout->addLayout(row);
            return input;
        };
        m_limit = field("maxSearchResults", "查询结果上限（条）", maxSearchResults, 1);
        m_changes = field("maxTransfers", "默认最多换乘（次）", defaults.maxTransfers, 0);
        m_wait = field("minTransferMinutes", "最短换乘间隔（分钟）", defaults.minTransferMinutes, 0);
        m_maxWait=field("maxWaitMinutes","最长候补等待（分钟）",defaults.maxWaitMinutes,1);
        m_cutoff=field("departureCutoffMinutes","发车前停止兑现（分钟）",defaults.departureCutoffMinutes,0);
        layout->addWidget(theme::label("极光深色主题    ·    已有候补的截止时间保持不变","caption"));
    }

    auto *buttons = new QHBoxLayout;
    auto *cancel = new QPushButton("取消");
    auto *apply = new QPushButton("应用");
    apply->setProperty("role", "primary");
    apply->setObjectName("applySettings");
    apply->setDefault(true);
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(apply);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(apply, &QPushButton::clicked, this, &QDialog::accept);
}

DisplayOptions SettingsDialog::options() const
{
    return {m_animations->isChecked(), m_seconds->isChecked()};
}

int SettingsDialog::maxSearchResults() const
{
    return m_limit ? m_limit->value() : 0;
}

void SettingsDialog::applyQuerySettings(SystemSettings &settings) const
{
    if (!m_limit) return;
    settings.maxSearchResults = maxSearchResults();
    settings.maxWaitMinutes=m_maxWait->value();
    settings.departureCutoffMinutes=m_cutoff->value();
    settings.maxTransfers = m_changes->value();
    settings.minTransferMinutes = m_wait->value();
}

} // namespace rail::ui
