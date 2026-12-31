// 只读队列轨迹。回放数据由已提交事务产生，展示完毕后恢复当前活动队列。
#pragma once
#include "services/WaitlistFulfillmentService.h"
#include <QTimer>
#include <QWidget>

namespace rail::ui {
class WaitQueueStrip final : public QWidget {
    Q_OBJECT
public:
    explicit WaitQueueStrip(QWidget *parent = nullptr);
    void display(const QVector<WaitOrder> &active, const ScanReport &scan, bool animate, int pending);
signals:
    void stepChanged(const QString &text);
protected:
    void paintEvent(QPaintEvent *) override;
private:
    void advance();
    QTimer m_playback;
    QVector<WaitAttempt> m_active;
    ScanReport m_scan;
    int m_cursor = -1;
    int m_pending = 0;
};
} // namespace rail::ui
