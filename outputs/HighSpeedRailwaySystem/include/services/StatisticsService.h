// 按快照计算。一旦失败调用方须展示错误，不能将默认数值视为有效统计。
#pragma once
#include "services/StatisticsTypes.h"
namespace rail {
class StatisticsService {
public:
    static ServiceResult calculate(const StatisticsSnapshot &,const StatisticsQuery &,StatisticsResult &);
    static ServiceResult getOverview(const StatisticsSnapshot &,stats::Overview &);
};
namespace stats {
QDate day(const QDateTime &time);
QDate bucket(QDate date,GroupBy group);
bool includes(const StatisticsQuery &q,QDate date);
QString className(SeatClass type);
struct Selection {
    StatisticsQuery query;
    QHash<QString,const Train *> runs;
    QHash<QString,OrderSource> sources;
    ServiceResult index(const StatisticsSnapshot &s);
    bool leg(const QString &id,SeatClass type) const;
    bool matches(const Order &order) const;
    QDate departure(const Order &order) const;
    bool cohort(const Order &order) const;
    bool event(const Order &order,const QDateTime &time) const;
};
ServiceResult add(qint64 &total,qint64 delta);
Ranks rank(const Ranks &items,bool ratio=false);
}
}
