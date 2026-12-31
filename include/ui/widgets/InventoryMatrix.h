// 区间库存与退票页共用的只读视图。所有格子的真实占用由服务投影提供。
#pragma once
#include "models/SeatInventoryView.h"
#include <QTableWidget>

namespace rail::ui {
class InventoryMatrix final : public QTableWidget {
public:
    enum class Phase { Current, Pending, Projected, Committed };
    explicit InventoryMatrix(QWidget *parent = nullptr);
    void display(const SeatInventoryView &view, Phase phase = Phase::Current,
                 const QStringList &highlight = {});
private:
    void renderRow(int row, const SeatInventoryRow &item, int from, int to, Phase phase);
};
} // namespace rail::ui
