// 只导出聚合结果。用户文本与程序生成的有符号整数严格区分。
#pragma once
#include "services/StatisticsTypes.h"
namespace rail {
enum class Report { Finance, Trend, Trains, Intervals, Waits };
class StatisticsCsv {
public:
    static QStringList names();
    static QString scope(const StatisticsResult &r);
    static QByteArray encode(const StatisticsResult &r,Report kind);
    static ServiceResult save(const StatisticsResult &r,Report kind,const QString &path);
};
}
