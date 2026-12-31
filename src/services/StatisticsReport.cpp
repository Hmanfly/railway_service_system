// 统一入口一次建立索引，各领域从同一修订读取。任何错误都不发布部分结果。
#include "services/FinancialStatistics.h"
#include "services/PassengerStatistics.h"
#include "services/InventoryStatistics.h"
#include "services/TransferStatistics.h"
#include "services/WaitlistStatistics.h"
#include "services/InventoryRecoveryService.h"

namespace rail {
namespace {
using Code=ServiceResult::Code;
// 对副本重放有效订单，检测尚未入账的手工占用。正式管理器从不传给恢复服务。
ServiceResult compareInventory(const StatisticsSnapshot &s)
{
    TrainManager rebuilt;
    for (const auto &t:s.runs)
        if (auto status=rebuilt.addTrain(t); !status.ok()) return status;
    if (auto status=InventoryRecoveryService::recover(rebuilt,s.orders); !status.ok()) return status;
    const auto runs=rebuilt.getAllTrains();
    for (int i=0;i<runs.size();++i) {
        const auto &seats=runs.at(i).seats;
        for (int j=0;j<seats.size();++j)
            if (seats.at(j).occupiedByOrderID!=s.runs.at(i).seats.at(j).occupiedByOrderID)
                return {Code::SeatConflict,"订单与区间库存发生冲突，请重新加载后统计"};
    }
    return {Code::Success,{}};
}
}
ServiceResult StatisticsService::calculate(const StatisticsSnapshot &s,const StatisticsQuery &q,StatisticsResult &out)
{
    stats::Selection scope;
    scope.query=q;
    if (auto status=scope.index(s); !status.ok()) return status;
    if (auto status=compareInventory(s); !status.ok()) return status;
    StatisticsResult r;
    r.query=q;
    r.generatedAt=s.generatedAt.toOffsetFromUtc(28800);
    r.revision=s.revision;
    r.demo=s.demo;
    if (auto status=stats::financial(s,scope,r.finance); !status.ok()) return status;
    if (auto status=stats::passengers(s,scope,r.passengers); !status.ok()) return status;
    if (auto status=stats::inventory(s,q,r.passengers,r.inventory); !status.ok()) return status;
    if (auto status=stats::waits(s,q,r.waits); !status.ok()) return status;
    if (auto status=stats::transfers(s,scope,r.passengers); !status.ok()) return status;
    if (r.finance.missingRefunds || r.finance.cancellations) r.warnings<<r.finance.reconciliation;
    if (r.waits.missingTimes) r.warnings<<"候补时间记录不完整";
    if (r.passengers.unknown) r.warnings<<QString("%1 笔订单来源未知").arg(r.passengers.unknown);
    out=std::move(r);
    return {Code::Success,{}};
}

// 首页无需构造热力矩阵。今日流量取业务时钟对应日桶，存量始终取当前快照。
ServiceResult StatisticsService::getOverview(const StatisticsSnapshot &s,stats::Overview &out)
{
    stats::Selection scope;
    if (auto status=scope.index(s); !status.ok()) return status;
    stats::Finance f;
    if (auto status=stats::financial(s,scope,f); !status.ok()) return status;
    stats::Overview r;
    r.trains=s.runs.size();
    for (const auto &o:s.orders) r.active+=occupiesInventory(o.status);
    for (const auto &w:s.waits) r.waiting+=w.status==WaitStatus::WAITING;
    auto today=f.trends.value(stats::day(s.generatedAt));
    r.todaySold=today.tickets;
    r.todayRefunded=today.refundedTickets;
    if (!f.missingRefunds) r.todayNet=today.net.value_or(0);
    r.sales=f.sales;
    out=r;
    return {Code::Success,{}};
}
}
