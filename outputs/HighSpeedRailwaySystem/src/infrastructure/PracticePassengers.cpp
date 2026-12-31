// 只为内置模拟线路导入虚构旅客。出票、候补和日志共用票务事务，余票始终由订单恢复。
#include "infrastructure/ApplicationController.h"
#include "services/BookingTransactionService.h"
#include "services/DeadlineService.h"
#include <QSet>
#include <limits>

namespace rail {
namespace {
using Code = ServiceResult::Code;

// 联系号按场景和运行日区分，便于在「我的订单」精确找到某一天的模拟旅客。
BookingRequest group(const Train &run, int role, QStringList names, SeatClass type, int end)
{
    BookingRequest r;
    r.passengerNames = std::move(names);
    r.passengerCount = int(r.passengerNames.size());
    r.phoneNumber = "10000000" + QString::number(role) + run.serviceDate.toString("dd");
    r.idempotencyKey = "practice-dec26-" + run.runID + "-" + QString::number(role);
    r.legs.append({run.runID, 0, end, run.serviceDate, {}});
    r.legs.last().preference.seatClass = type;
    return r;
}

// 每个运行实例最多一笔模拟团体票，不同日期、车次的座位彼此独立。
BookingRequest passengers(const Train &run)
{
    const int end = int(run.stations.size()) - 1;
    if (run.trainNumber == "D305")
        return group(run, 1, {"林晓","沈舟","何悦","方辰","陆言","许宁","陈朔","叶晴","周霖","孟星"},
                     SeatClass::Second, end);
    if (run.trainNumber == "G815")
        return group(run, 2, {"苏禾","姜宁","江宇","程音"}, SeatClass::First, end);
    if (run.trainNumber == "G701") {
        const QStringList names{"顾秋","李航","田青","安琪","韩陆","齐可","白洋"};
        return group(run, 5, names.mid(0, 3 + run.serviceDate.day() % 5), SeatClass::Second, 2);
    }
    if (run.trainNumber == "G915")
        return group(run, 6, {"唐歌","严一"}, SeatClass::Business, end);
    if (run.trainNumber == "C202")
        return group(run, 7, {"吴文","王珂","钟林"}, SeatClass::Second, end);
    return {};
}

QSet<QString> referencedRuns(const BookingState &state)
{
    QSet<QString> used;
    for (const auto &order : state.orders.getAllOrders()) {
        for (const auto &leg : order.legs) used.insert(leg.runID);
        for (const auto &change : order.changeHistory)
            for (const auto &leg : change.previousLegs) used.insert(leg.runID);
    }
    for (const auto &wait : state.waitlist.getAllOrders())
        for (const auto &leg : wait.requestedLegs) used.insert(leg.trainRunID);
    return used;
}
} // namespace

// 仅在此翻译单元内组装初始交易。先恢复一遍团体票库存，再由候补服务判断是否确实缺票。
class PracticePassengers final {
public:
    static ServiceResult import(BookingState &state, const StateDataStore &store, const SystemSettings &settings,
                                const QVector<Train> &plans, const QDateTime &now)
    {
        const auto used = referencedRuns(state);
        QVector<Train> eligible;
        for (const auto &plan : plans) {
            if (used.contains(plan.runID) || passengers(plan).legs.isEmpty()) continue;
            const auto actual = state.trains.findTrain(plan.runID);
            if (actual && JsonDataStore::encodePlans({*actual}) == JsonDataStore::encodePlans({plan}))
                eligible.append(plan);
        }
        if (eligible.isEmpty()) return {Code::Success, {}};

        const ServiceResult ready{Code::Success, {}};
        const auto clock = [now] { return now; };
        BookingService booking(state, store, settings, ready, clock);
        // 仅这批模拟排队者使用长等待期，仍由首段发车截止时间封顶。用户设置保持原样。
        auto rules = settings;
        rules.maxWaitMinutes = 31 * 24 * 60;
        WaitlistService waitlist(state, store, rules, ready, clock);
        auto seed = [&](const BookingState &disk, StateData &data) -> ServiceResult {
            if (!disk.journal.pending.isEmpty() && disk.waitlist.getWaitingCount())
                return {Code::InUse, "请先完成候补调度后重新加载内置线路"};
            QVector<Train> queues;
            for (const auto &run : eligible) {
                const auto departure = run.stations.first().departureTime;
                const auto cutoff = DeadlineService::departureCutoff(departure, settings);
                // 仅模拟历史订单采用过去的购买时刻，不修改应用时钟，也不为过期班次排队。
                const auto created = qMin(now.addSecs(-60), cutoff.addSecs(-3600));
                if (auto s = issue(booking, disk, data, passengers(run), created); !s.ok()) return s;
                if (run.trainNumber == "G815" && cutoff > now) queues.append(run);
            }
            data.updatedAt = now;
            if (queues.isEmpty()) return {Code::Success, {}};
            BookingState sold;
            auto result = StateDataStore::prepare(disk.trains.getAllTrains(), data, sold);
            if (!result.ok()) return result;
            for (const auto &run : queues) {
                const int end = int(run.stations.size()) - 1;
                // 四席释放后，先兑现三人组，余下一席无法满足后面的两人组。
                for (const auto &r : {group(run, 3, {"夏雨","余安","邓月"}, SeatClass::First, end),
                                      group(run, 4, {"罗川","陆遥"}, SeatClass::First, end)}) {
                    WaitOrder wait;
                    if (auto s = waitlist.quote(sold, r, wait); !s.ok()) return s;
                    if (auto s = waitlist.stage(data, wait); !s.ok()) return s;
                }
            }
            return {Code::Success, {}};
        };
        return BookingTransactionService(state, store).transact({}, seed);
    }

private:
    static ServiceResult issue(const BookingService &booking, const BookingState &disk, StateData &data,
                               const BookingRequest &r, const QDateTime &created)
    {
        if (data.nextOrderSequence == std::numeric_limits<qint64>::max())
            return {Code::InvalidData, "订单序号已达上限"};
        BookingPreview preview;
        if (auto s = booking.plan(disk, r, created, preview); !s.ok()) return s;
        Order order;
        const auto result = BookingService::makeOrder(r, preview, created, data.nextOrderSequence, false, order);
        if (!result.ok()) return result;
        return BookingTransactionService::stageOrder(data, order);
    }
};

ServiceResult ApplicationController::populateDecember(const QVector<Train> &plans)
{
    return PracticePassengers::import(m_state, m_stateStore, m_settings, plans, now());
}
} // namespace rail
