// 每笔原始销售仅计一次。按交易日分开入账，按乘车日查询则选整单生命周期。
#include "services/FinancialStatistics.h"

namespace rail::stats {
namespace {
using Code=ServiceResult::Code;
const ServiceResult overflow{Code::InvalidData,"财务金额或张数超出整数范围"};
enum class Entry { Sale, Payment, Difference, Refund };

bool record(Flow &f,Entry type,Money amount,int people)
{
    switch (type) {
    case Entry::Sale:
        return add(f.sales,amount).ok() && add(f.tickets,people).ok() && add(f.purchases,1).ok();
    case Entry::Payment: return add(f.payments,amount).ok();
    case Entry::Difference: return add(f.differences,amount).ok();
    case Entry::Refund: return add(f.refunds,amount).ok() && add(f.refundedTickets,people).ok();
    }
    return false;
}

bool finalize(Flow &f,bool missing)
{
    // 分步检查中间累计值，瀑布图每一级也必须能用整数分表示。
    Money value=f.sales;
    if (!add(value,f.payments).ok() || !add(value,-f.differences).ok() || !add(value,-f.refunds).ok()) return false;
    if (!missing) f.net=value;
    return true;
}

bool account(const Order &o,const Selection &selection,Finance &f)
{
    const auto &q=selection.query;
    auto post=[&](QDateTime time,Entry type,Money cents) {
        // 趋势始终按交易实际发生日分组，乘车日期仅限定所选订单。
        auto &group=f.trends[bucket(day(time),q.group)];
        return record(f,type,cents,o.ticketCount) && record(group,type,cents,o.ticketCount);
    };
    if (selection.event(o,o.createTime)) {
        auto price=o.changeHistory.isEmpty()?o.totalAmount:o.changeHistory.first().previousAmount;
        auto source=selection.sources.value(o.orderID);
        auto &part=source==OrderSource::Direct?f.direct:source==OrderSource::Fulfilled?f.fulfilled:f.unknown;
        if (!add(part,price).ok() || !post(o.createTime,Entry::Sale,price)) return false;
        if (o.status==OrderStatus::CANCELLED) ++f.cancellations;
    }
    if (occupiesInventory(o.status) && !add(f.activeAmount,o.totalAmount).ok()) return false;
    auto &c=f.changes;
    int operations=0;
    for (const auto &item:o.changeHistory) {
        if (!selection.event(o,item.changeTime)) continue;
        ++operations;
        const auto delta=item.priceDifference;
        if (delta>0) ++c.up;
        else if (delta<0) ++c.down;
        else ++c.even;
        if (!post(item.changeTime,delta<0?Entry::Difference:Entry::Payment,qAbs(delta))) return false;
    }
    c.orders+=operations>0;
    c.repeated+=operations>1;
    if (o.refund && selection.event(o,o.refund->refundTime))
        return post(o.refund->refundTime,Entry::Refund,o.refund->refundAmount);
    // 无凭证的退款无法放入任何日桶。若订单在期间结束后才创建则不可能影响该期。
    if (o.status==OrderStatus::REFUNDED && !o.refund &&
        (q.allTime() || q.basis==DateBasis::Departure || day(o.createTime)<q.end)) ++f.missingRefunds;
    return true;
}
}

ServiceResult financial(const StatisticsSnapshot &s,const Selection &selection,Finance &out)
{
    Finance f;
    const auto &q=selection.query;
    for (const auto &o:s.orders) {
        if (!selection.matches(o) || (q.basis==DateBasis::Departure && !selection.event(o,o.createTime))) continue;
        if (!account(o,selection,f)) return overflow;
    }
    if (!finalize(f,f.missingRefunds)) return overflow;
    for (auto &row:f.trends) if (!finalize(row,f.missingRefunds)) return overflow;
    if (f.purchases) f.meanSale=f.sales/f.purchases;
    if (f.changes.count()) f.changes.meanDifference=(f.payments-f.differences)/f.changes.count();
    if (f.missingRefunds) f.reconciliation=QString("%1 笔历史退款缺凭证，净收入未知").arg(f.missingRefunds);
    else if (f.cancellations) f.reconciliation="取消订单缺少资金调整明细，无法核对";
    else if (!q.allTime() && q.basis==DateBasis::Transaction) f.reconciliation="期间资金变化，不能与当前余额直接核对";
    else if (*f.net!=f.activeAmount) f.reconciliation="净额与有效票款不一致，请检查数据";
    else {
        f.balanced=true;
        f.reconciliation="全生命周期净额与有效票款一致";
    }
    out=std::move(f);
    return {Code::Success,{}};
}
}
