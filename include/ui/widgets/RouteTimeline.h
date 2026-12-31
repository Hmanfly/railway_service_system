// 单条路线的只读时间轴。图形与文字使用同一组行中心，滚动或变宽后仍对齐。
#pragma once
#include "services/TransferSearchTypes.h"
#include <QWidget>

class QTimer;
class QGridLayout;

namespace rail::ui {
class RouteTimeline final : public QWidget {
    Q_OBJECT
public:
    // 行程由查询服务生成。只绘制真实时刻和余票，不推算列车的实时位置。
    RouteTimeline(const TransferRoute &route, bool animate, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void station(int row, const QDateTime &time, const QString &name, const QString &tag);
    void addRide(const TransferRoute &route, int index);
    void durationSummary(const ItineraryResult &trip);
    QGridLayout *m_grid;
    bool m_showOffsets = false;
    QList<QWidget *> m_stops;
    QTimer *m_timer = nullptr;
    int m_tick = 0;
};
} // namespace rail::ui
