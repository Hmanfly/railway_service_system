// 单机订单事务。恢复、读取最新版本、构建候选及持久化均在同一目录锁保护下执行。
#pragma once

#include "infrastructure/StateDataStore.h"
#include "infrastructure/JsonDataStore.h"

namespace rail {

class BookingTransactionService {
public:
    BookingTransactionService(BookingState &live, const StateDataStore &store)
        : m_live(live), m_store(store) {}

    // 启动或手动重载。失败时保留上一次完整的管理器，调用方暂停使用。
    [[nodiscard]] ServiceResult restore();
    using Replay = std::function<ServiceResult(const Order &)>;
    using Builder = std::function<ServiceResult(const BookingState &, Order &)>;
    // builder 只能读取锁内重新加载的状态。成功时一次追加一张含全部行程段的订单。
    [[nodiscard]] ServiceResult append(const Builder &builder, Order &output,
                                       const QString &requestKey = {}, const Replay &repeatPurchase = {});

private:
    friend class PracticePassengers;
    friend class RefundService;
    friend class TrainAdminService;
    friend class ChangeService;
    using ChangeReplay = std::function<ServiceResult(const ChangeRecord &)>;
    friend class WaitlistService;
    friend class WaitlistFulfillmentService;
    // 回调均无正式写权限。命中已持久化的请求键时，只允许核验后返回原结果。
    using Change = std::function<ServiceResult(const BookingState &, StateData &)>;
    using Verify = std::function<ServiceResult(const BookingState &, const BookingState &)>;
    [[nodiscard]] ServiceResult transact(const QString &key, const Change &change,
                                         const Replay &replay = {}, const Verify &verify = {},
                                         const Replay &repeatPurchase = {}, const ChangeReplay &repeatChange = {});
    static ServiceResult stageOrder(StateData &data, const Order &order);
    static bool sameInventory(const TrainManager &left, const TrainManager &right);

    BookingState &m_live;
    const StateDataStore &m_store;
};

} // namespace rail
