// 同一套只读自绘图表；命中区随每帧几何重建，选中信号仅携带局部索引。
#pragma once
#include "services/StatisticsTypes.h"
#include <QWidget>
#include <QPainterPath>

namespace rail::ui {
class StatisticsChart final : public QWidget {
    Q_OBJECT
public:
    enum Kind { Trend, Waterfall, Heatmap, Ranking, Waits, Trips };
    explicit StatisticsChart(Kind kind,bool animate=false);
    void showFinance(const stats::Finance &finance);
    void showTrain(const stats::TrainUse &train);
    void showRanks(const stats::Ranks &ranks);
    void showWaits(const stats::WaitStats &waits);
    void showTrips(const stats::JourneyStats &trips);
signals:
    void selected(int index);
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
private:
    struct Target { QPainterPath shape; QString hint; int index; };
    void zone(QRectF area,QString hint,int index=-1);
    void text(QPainter &p,QRectF area,QString value,const char *color,int align=Qt::AlignCenter);
    void trend(QPainter &p);
    void waterfall(QPainter &p);
    void heatmap(QPainter &p);
    void ranking(QPainter &p);
    void donut(QPainter &p);
    void trips(QPainter &p);
    void empty(QPainter &p,QString reason="当前范围暂无数据");
    Kind m_kind;
    stats::Finance m_finance;
    stats::TrainUse m_train;
    stats::Ranks m_ranks;
    stats::WaitStats m_waits;
    stats::JourneyStats m_trips;
    QVector<Target> m_zones;
    std::array<bool,5> m_on{true,true,true,true,true};
    qreal m_progress=1;
};
}
