// 用只读站点序列绘制当前乘车区间。独立于库存来源，可供后续行程和选座页复用。
#pragma once

#include <QStringList>
#include <QWidget>

namespace rail::ui {

class IntervalStrip final : public QWidget {
public:
    explicit IntervalStrip(QWidget *parent = nullptr);
    void setInterval(const QStringList &stations, int from, int to);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QStringList m_stations;
    int m_from = -1;
    int m_to = -1;
};

} // namespace rail::ui
