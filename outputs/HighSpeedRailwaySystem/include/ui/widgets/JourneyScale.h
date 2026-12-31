// 以实际毫秒轴显示每段乘车和等候，横坐标可反查对应时刻。
#pragma once
#include "models/ItineraryResult.h"
#include <QWidget>

namespace rail::ui {
class JourneyScale final : public QWidget {
    Q_OBJECT
public:
    explicit JourneyScale(const ItineraryResult &trip, QWidget *parent = nullptr);
    double fraction(const QDateTime &instant) const;
protected:
    void paintEvent(QPaintEvent *) override;
    bool event(QEvent *event) override;
private:
    QDateTime m_first, m_last;
    struct Period {
        QDateTime from, to;
        QString name;
        QColor color;
    };
    QVector<Period> m_periods;
};
} // namespace rail::ui
