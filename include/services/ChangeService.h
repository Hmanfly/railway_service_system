// 整单改签。仅在事务候选中释放旧座，名单、端点及正式订单号不可变。
#pragma once
#include "services/ChangeTypes.h"
#include "models/SeatInventoryView.h"

namespace rail {
class ChangeService final {
public:
    using Simulation = std::function<bool(const SettlementResult &)>;
    using Listener = std::function<void(const InventoryChangeEvent &)>;
    ChangeService(BookingState &state, const StateDataStore &store, const SystemSettings &settings,
                  const ServiceResult &status, BookingService::Clock clock, Listener listener = {});
    // 正数分金额，超出合法范围直接报错。模拟器只返回决策，禁止执行外部扣款。
    static ServiceResult calculatePriceDifference(Money oldPrice, Money newPrice, SettlementResult &result);
    static ServiceResult settle(SettlementResult &result, const Simulation &simulation = {});
    // 资格和查询快照均重新核对原座位归属，截止点本身不可改签。
    ServiceResult eligibility(const QString &id, QDateTime &cutoff) const;
    ServiceResult snapshot(const QString &id, TransferSnapshot &snapshot) const;
    ServiceResult seatView(const QString &id, const BookingLeg &leg, SeatInventoryView &view,
                           SeatAllocationPlan &plan) const;
    ServiceResult previewChange(const ChangeRequest &request, ChangePreview &preview) const;
    ServiceResult changeOrder(const ChangeRequest &request, const ChangePreview &confirmed,
                              ChangeRecord &result, const Simulation &simulation = {});
    QVector<ChangeRecord> getChangeHistory(const QString &orderID) const;
    std::optional<ChangeRecord> findChangeRecord(const QString &orderID, const QString &changeID) const;
private:
    ServiceResult allocateNewJourney(BookingState &trial,const BookingRequest &request,
                                     const QDateTime &now,ChangePreview &preview) const;
    ServiceResult candidate(const BookingState &source, const QString &id, const QDateTime &now,
                            BookingState &trial, ChangePreview &preview) const;
    static QByteArray digest(const ChangeRequest &request, const ChangePreview &preview);
    ServiceResult build(const BookingState &source, const ChangeRequest &request, const QDateTime &now,
                        const QString &changeID, ChangePreview &preview) const;
    BookingState &m_state;
    const StateDataStore &m_store;
    const SystemSettings &m_settings;
    const ServiceResult &m_status;
    BookingService::Clock m_clock;
    Listener m_listener;
};
} // namespace rail
