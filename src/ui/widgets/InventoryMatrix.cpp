// 同一套区间渲染，退票时附加文字和高亮。候选空闲和已提交空闲的标签互异。
#include "ui/widgets/InventoryMatrix.h"
#include "ui/DesignTokens.h"
#include <QHeaderView>

namespace rail::ui {
namespace {

QTableWidgetItem *cell(const QString &text, const char *color)
{
    auto *item = new QTableWidgetItem(text);
    item->setTextAlignment(Qt::AlignCenter);
    item->setForeground(QColor(color));
    item->setToolTip(text);
    return item;
}

} // namespace

InventoryMatrix::InventoryMatrix(QWidget *parent) : QTableWidget(parent)
{
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionMode(QAbstractItemView::NoSelection);
    setShowGrid(false);
    setAlternatingRowColors(true);
    verticalHeader()->hide();
    verticalHeader()->setMinimumSectionSize(26);
    horizontalHeader()->setFixedHeight(42);
}

void InventoryMatrix::display(const SeatInventoryView &view, Phase phase, const QStringList &highlight)
{
    QStringList titles{"车厢", "座位编号", "全段状态"};
    for (int i = 0; i + 1 < view.stations.size(); ++i)
        titles.append(view.stations[i] + " → " + view.stations[i + 1]);
    setColumnCount(static_cast<int>(titles.size()));
    setHorizontalHeaderLabels(titles);
    auto *header = horizontalHeader();
    const bool compact = phase != Phase::Current;
    verticalHeader()->setDefaultSectionSize(compact ? 28 : 35);
    header->setMinimumSectionSize(compact ? 64 : 110);
    header->setSectionResizeMode(QHeaderView::Stretch);
    header->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    if (compact) {
        header->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        header->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    }
    for (int i = 0; i < titles.size(); ++i) {
        horizontalHeaderItem(i)->setToolTip(titles.at(i));
        if (compact && i >= 3 && header->fontMetrics().horizontalAdvance(titles.at(i)) + 18
                > (width() - 240) / (titles.size() - 3))
            header->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    }
    setRowCount(static_cast<int>(view.rows.size()));
    int first = -1;
    for (int i = 0; i < view.rows.size(); ++i) {
        const auto &row = view.rows.at(i);
        const bool selected = highlight.contains(row.seatID);
        if (first < 0 && selected)
            first = i;
        renderRow(i, row, view.fromIndex, view.toIndex, selected ? phase : Phase::Current);
    }
    if (first >= 0)
        scrollToItem(item(first, view.fromIndex + 3), QAbstractItemView::EnsureVisible);
}

void InventoryMatrix::renderRow(int row, const SeatInventoryRow &item, int from, int to, Phase phase)
{
    setItem(row, 0, cell(QString("%1 车").arg(item.carriageNumber, 2, 10, QChar('0')), tokens::secondary));
    setItem(row, 1, cell(item.seatID, tokens::text));
    setItem(row, 2, item.available ? cell("可用", tokens::success) : cell("不可用", tokens::warning));
    for (int i = 0; i < item.owners.size(); ++i) {
        const bool inRange = i >= from && i < to;
        const int owner = item.owners.at(i);
        auto *section = cell(owner ? QString("占用 %1").arg(owner, 2, 10, QChar('0')) : "空闲",
                             inRange ? (owner ? tokens::warning : tokens::success) : tokens::secondary);
        if (inRange) {
            QColor tint(owner ? tokens::warning : tokens::success);
            tint.setAlpha(row % 2 ? 38 : 26);
            section->setBackground(tint);
        }
        if (inRange && phase != Phase::Current) {
            const bool pending = phase == Phase::Pending;
            const auto label = pending ? QString("待释放") : phase == Phase::Projected
                ? QString("预计空闲") : owner ? QString("已再售") : QString("已释放");
            QColor color(pending ? tokens::warning : owner ? tokens::secondary : tokens::success);
            section->setText(label);
            section->setToolTip(item.seatID + " · " + label);
            section->setForeground(color);
            color.setAlpha(70);
            section->setBackground(color);
        }
        setItem(row, i + 3, section);
    }
}

} // namespace rail::ui
