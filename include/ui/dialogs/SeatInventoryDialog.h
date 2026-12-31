// 座位区间只读检查窗口。可切换起止站与席别，不提供库存写入口。
#pragma once

#include "models/SeatInventoryView.h"
#include <QDialog>

class QComboBox;
class QLabel;
namespace rail { class ApplicationController; struct TransferRoute; struct ServiceResult; }

namespace rail::ui {

class IntervalStrip;
class InventoryMatrix;

class SeatInventoryDialog final : public QDialog {
    Q_OBJECT
public:
    SeatInventoryDialog(const ApplicationController &controller, const SeatInventoryView &initial,
                        QWidget *parent = nullptr);

    void refresh();
    [[nodiscard]] ServiceResult offer(int count, TransferRoute &route) const;
signals:
    void intervalChanged();
private:
    qint64 m_displayRevision=-1;
    void populateDestinations(int preferred);

    void render(const SeatInventoryView &view);

    const ApplicationController &m_controller;
    QString m_runID;
    QStringList m_stations;
    QComboBox *m_from;
    QComboBox *m_to;
    QComboBox *m_class;
    QLabel *m_count;
    IntervalStrip *m_strip;
    InventoryMatrix *m_matrix;
};

} // namespace rail::ui
