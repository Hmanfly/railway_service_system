// 候补接受的是明确选择的完整行程。沿用购票请求，报价保存到候补而非一张临时票。
#pragma once
#include "services/BookingService.h"

namespace rail {
class WaitlistService final {
public:
    WaitlistService(BookingState &state, const StateDataStore &store, const SystemSettings &settings,
                    const ServiceResult &status, BookingService::Clock clock);
    [[nodiscard]] ServiceResult validateWaitRequest(const BookingRequest &request) const;
    // 试算整单、锁定每段报价和偏好，不写文件，不保留座位。可直接购买或到期时拒绝。
    [[nodiscard]] ServiceResult previewWaitOrder(const BookingRequest &request, WaitOrder &output) const;
    // 可传入用户已核对的快照。锁内重新验证，成功才返回带有提交序号的候补。
    [[nodiscard]] ServiceResult createWaitOrder(const BookingRequest &request, WaitOrder &output,
                                                 const WaitOrder *confirmed = nullptr);
    [[nodiscard]] ServiceResult cancelWaitOrder(const QString &id, const QString &phone);
    [[nodiscard]] std::optional<WaitOrder> findWaitOrder(const QString &id) const;
    [[nodiscard]] QVector<WaitOrder> findByPhone(const QString &phone) const;
    [[nodiscard]] QVector<WaitOrder> getWaitingList() const;
    [[nodiscard]] QVector<WaitOrder> history() const;
    [[nodiscard]] ServiceResult availability() const;

private:
    friend class PracticePassengers;
    static ServiceResult stage(StateData &data, WaitOrder &w);
    ServiceResult quote(const BookingState &state, const BookingRequest &request, WaitOrder &output) const;
    BookingState &m_state;
    const StateDataStore &m_store;
    const SystemSettings &m_settings;
    const ServiceResult &m_status;
    BookingService::Clock m_clock;
};
} // namespace rail
