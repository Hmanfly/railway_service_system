// 改签与购票竞争同一份库存，只通过原有事务入口发布。
#include "services/ChangeService.h"
#include "services/BookingTransactionService.h"
#include "services/OperationLogService.h"
#include "services/ChangeRules.h"

namespace rail {
ServiceResult ChangeService::changeOrder(const ChangeRequest &r,const ChangePreview &shown,
                                         ChangeRecord &output,const Simulation &simulation)
{
    using Code=ServiceResult::Code;
    if (!m_status.ok()) return m_status;
    const auto &offer=shown.proposal;
    if (offer.confirmation!=digest(r,shown) || offer.settlementStatus!=SettlementStatus::Pending)
        return {Code::StaleState,"确认内容已变化，请重新预览"};
    ChangeRecord receipt;
    InventoryChangeEvent event;
    // 重试只返回对应那一次的回执。之后即使已经再次改签，也不会倒退到旧行程。
    auto replay=[&](const ChangeRecord &saved)->ServiceResult {
        if (saved.orderID!=r.orderID || saved.confirmation!=offer.confirmation)
            return {Code::DuplicateRequest,"此请求键已经用于其他改签"};
        receipt=saved;
        return {Code::Success,{}};
    };
    auto replace=[&](const BookingState &disk,StateData &data)->ServiceResult {
        if (!disk.journal.pending.isEmpty() && disk.waitlist.getWaitingCount())
            return {Code::InUse,"库存正在优先处理候补，请稍后重新预览"};
        const auto now=m_clock();
        ChangePreview fresh;
        if (auto status=build(disk,r,now,offer.changeID,fresh); !status.ok()) return status;
        if (fresh.proposal.confirmation!=offer.confirmation)
            return {Code::StaleState,"订单、库存或报价已变化，请重新确认"};
        receipt=fresh.proposal;
        SettlementResult payment;
        auto quote=calculatePriceDifference(receipt.previousAmount,receipt.newAmount,payment);
        if (!quote.ok()) return quote;
        if (auto result=settle(payment,simulation); !result.ok()) return result;
        receipt.settlementStatus=payment.status;
        receipt.changeTime=now;
        receipt.committedRevision=data.revision;
        for (auto &order:data.orders) {
            if (order.orderID!=r.orderID) continue;
            order.legs=receipt.newLegs;
            order.expectedLegCount=int(order.legs.size());
            order.totalAmount=receipt.newAmount;
            order.updatedAt=now;
            order.changeHistory.append(receipt);
            OperationLogService::append(data.journal,OperationType::Change,now,data.revision,r.orderID);
            event={InventoryChangeEvent::Type::JourneyChange,receipt.changeID,r.orderID,
                   changes::released(receipt),data.revision,now};
            if (!event.intervals.isEmpty()) data.journal.pending.append(event);
            data.updatedAt=now;
            return {Code::Success,{}};
        }
        return {Code::NotFound,"原订单已不存在"};
    };
    BookingTransactionService transaction(m_state,m_store);
    auto status=transaction.transact(r.replacement.idempotencyKey,replace,{},{},{},replay);
    if (!status.ok()) return status;
    output=std::move(receipt);
    // 锁已释放，回调仅唤醒消费者。幂等重放没有构造 event，不重复通知。
    if (m_listener && !event.intervals.isEmpty()) {
        try { m_listener(event); }
        catch (...) { status.message="改签已保存，库存通知待重扫"; }
    }
    return status;
}
} // namespace rail
