// 结算只计算候选结果，唯一的结算事实是与新订单同时提交的改签记录。
#include "services/ChangeService.h"
namespace rail {
using Code = ServiceResult::Code;
ServiceResult ChangeService::calculatePriceDifference(Money before, Money after, SettlementResult &out)
{
    if (before<=0 || after<=0) return {Code::InvalidData,"改签金额须为正整数分"};
    // 两数同为正 qint64，差的绝对值至多 MAX-1，取反也不会溢出。
    out={};
    out.difference=after-before;
    if (out.difference>0) {
        out.type=SettlementType::Payment;
        out.additionalPayment=out.difference;
    } else if (out.difference<0) {
        out.type=SettlementType::Refund;
        out.additionalRefund=-out.difference;
    }
    return {Code::Success,{}};
}

ServiceResult ChangeService::settle(SettlementResult &result,const Simulation &simulation)
{
    if (result.difference && simulation && !simulation(result)) {
        result.status=SettlementStatus::Failed;
        return {Code::InvalidData,"模拟结算失败，原票仍有效"};
    }
    result.status=SettlementStatus::Settled;
    return {Code::Success,{}};
}
} // namespace rail
