// 统计输入是同一次读取的业务值。结果不携带乘客名单、电话或管理器地址。
#pragma once
#include "models/Train.h"
#include "models/Order.h"
#include "models/WaitOrder.h"
#include "models/OperationLogRecord.h"
#include "models/SeatInventoryView.h"
#include "common/ServiceResult.h"
#include <QHash>
#include <QMap>
#include <array>

namespace rail {
enum class DateBasis { Transaction, Departure };
enum class GroupBy { Day, Week, Month };
enum class JourneyKind { All, Direct, Transfer };
enum class OrderSource { All, Direct, Fulfilled, Unknown };

struct StatisticsQuery {
    QDate start, end; // 北京时间 [start,end)，两个无效日期表示全期。
    QString runID, trainNumber;
    std::optional<SeatClass> seatClass;
    std::optional<OrderStatus> status;
    JourneyKind journey=JourneyKind::All;
    OrderSource source=OrderSource::All;
    DateBasis basis=DateBasis::Transaction;
    bool completedWaits=false;
    GroupBy group=GroupBy::Day;
    bool allTime() const { return !start.isValid() && !end.isValid(); }
};

struct StatisticsSnapshot {
    QVector<Train> runs;
    QVector<Order> orders;
    QVector<WaitOrder> waits;
    QVector<OperationLogRecord> logs;
    QDateTime generatedAt;
    qint64 revision=0;
    bool demo=false;
};

namespace stats {
struct Flow {
    Money sales=0, payments=0, differences=0, refunds=0;
    qint64 tickets=0, refundedTickets=0, purchases=0;
    std::optional<Money> net;
};
struct ChangeStats {
    qint64 orders=0, repeated=0, up=0, down=0, even=0;
    qint64 count() const { return up+down+even; }
    std::optional<Money> meanDifference;
};
struct Finance : Flow {
    Money direct=0, fulfilled=0, unknown=0, activeAmount=0;
    qint64 missingRefunds=0, cancellations=0;
    std::optional<Money> meanSale;
    QMap<QDate,Flow> trends;
    ChangeStats changes;
    QString reconciliation;
    bool balanced=false;
};
struct Ranking {
    QString label;
    qint64 value=0, capacity=0;
    QString runID;
};
using Ranks=QVector<Ranking>;
struct JourneyStats {
    std::array<qint64,4> counts{};
    std::array<QStringList,4> orders;
    std::optional<double> meanTransfers, meanMinutes, meanWaitMinutes;
    std::optional<Money> meanFare;
};
struct PassengerStats {
    qint64 orders=0, active=0, refunded=0, cancelled=0;
    qint64 directSales=0, fulfilled=0, unknown=0, people=0, legSeats=0;
    JourneyStats current, original;
    Ranks trains, activeTrains, sections, starts, ends, classes;
};
struct Interval {
    QString from,to;
    qint64 occupied=0, capacity=0;
    qint64 available() const { return capacity-occupied; }
};
struct TrainUse {
    QString runID, number;
    QDate date;
    QVector<Interval> intervals;
    QVector<SeatInventoryView> views;
    qint64 seats=0, occupied=0, cells=0, through=0, sold=0, active=0;
};
struct InventoryStats {
    QVector<TrainUse> runs;
    qint64 seats=0, occupied=0, cells=0, through=0;
    Ranks busiest, sections;
};
struct WaitStats {
    qint64 total=0, waiting=0, fulfilled=0, cancelled=0, expired=0, failed=0;
    qint64 attempts=0, bypasses=0, maxBypass=0, bypassed=0, missingTimes=0;
    qint64 multi=0, multiFulfilled=0;
    std::optional<double> success, closedSuccess, meanMinutes, maxMinutes, meanAttempts, meanBypass;
    QMap<qint64,qint64> attemptCounts;
    std::array<qint64,4> ages{};
    std::array<QStringList,5> records;
};
struct Overview {
    qint64 trains=0,active=0,waiting=0,todaySold=0,todayRefunded=0;
    Money sales=0;
    std::optional<Money> todayNet;
};
}
struct StatisticsResult {
    StatisticsQuery query;
    QDateTime generatedAt;
    qint64 revision=0;
    bool demo=false;
    stats::Finance finance;
    stats::PassengerStats passengers;
    stats::InventoryStats inventory;
    stats::WaitStats waits;
    QStringList warnings;
};
} // namespace rail
