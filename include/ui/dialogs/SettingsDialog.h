// 编辑显示偏好、查询上限与换乘默认值，确认后的保存交由控制器负责。
#pragma once

#include "models/SystemSettings.h"
#include <QDialog>

class QCheckBox;
class QSpinBox;

namespace rail::ui {

struct DisplayOptions {
    bool animations = true;
    bool showSeconds = true;
};

class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(DisplayOptions options, QWidget *parent = nullptr,
                            int maxSearchResults = 0, const SystemSettings &defaults = {});
    [[nodiscard]] DisplayOptions options() const;
    [[nodiscard]] int maxSearchResults() const;
    void applyQuerySettings(SystemSettings &settings) const;

private:
    QCheckBox *m_animations;
    QCheckBox *m_seconds;
    QSpinBox *m_limit = nullptr;
    QSpinBox *m_changes = nullptr;
    QSpinBox *m_maxWait=nullptr,*m_cutoff=nullptr;
    QSpinBox *m_wait = nullptr;
};

} // namespace rail::ui
