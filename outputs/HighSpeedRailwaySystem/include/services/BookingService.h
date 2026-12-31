// 正式购票入口。多段请求的乘客顺序固定，服务不信任界面传来的票价或座位。
#pragma once

#include "infrastructure/StateDataStore.h"
#include "models/SeatPreference.h"
#include "models/SeatAllocationPlan.h"
#include "services/TransferSearchTypes.h"
#include "models/SystemSettings.h"
#include <optional>

namespace rail {

struct BookingLeg {
    QString runID;
    int fromIndex = -1;
    int toIndex = -1;
    QDate boardingDate;
    SeatPreference preference;
    QStringList selectedSeatIDs{}; // 空列表使用自动分配，手动顺序即乘客顺序。
};

struct BookingRequest {
    QVector<BookingLeg> legs;
    int passengerCount = 0;
    QStringList passengerNames;
    QString phoneNumber;
    QString idempotencyKey;
    std::optional<TransferRoute> selection{}; // 查询时确认的值快照，直达旧接口可省略。
};

struct SeatInfo {
    int carriage;
    int row;
    QString label;
    SeatPosition position;
};

struct LegInfo {
    QString number;
    StationStop from;
    StationStop to;
    QVector<SeatInfo> seats; // 与乘客顺序一致，界面无需获得完整库存。
};

struct BookingPreview {
    qint64 revision = 0;
    QVector<OrderLeg> legs;
    QStringList explanations;
    Money totalAmount = 0;
    QByteArray confirmation; // 仅用于本次预览，与正式订单文件分离。
};

class BookingService final {
public:
    using Clock = std::function<QDateTime()>;
    BookingService(BookingState &state, const StateDataStore &store, const SystemSettings &settings,
                   const ServiceResult &status, Clock clock);

    // 预览与校验都不消耗序号、不锁座。确认时如座位或价格变化，要求重新预览。
    // 仅用于单段可视化选座。完整交易仍需 previewBooking 与 createBooking。
    [[nodiscard]] ServiceResult previewSeats(const BookingLeg &leg, int count, SeatAllocationPlan &output) const;
    [[nodiscard]] ServiceResult validateBookingRequest(const BookingRequest &request) const;
    [[nodiscard]] ServiceResult previewBooking(const BookingRequest &request, BookingPreview &output) const;
    [[nodiscard]] ServiceResult createBooking(const BookingRequest &request, Order &output,
                                               const BookingPreview *confirmed = nullptr);
    [[nodiscard]] std::optional<Order> findBooking(const QString &id) const;
    [[nodiscard]] QVector<Order> findBookingsByPhone(const QString &phone) const;
    [[nodiscard]] QVector<Order> getBookingHistory(const QString &keyword = {},
                       std::optional<OrderStatus> filter = {}, bool newestFirst = true) const;
    [[nodiscard]] LegInfo describe(const OrderLeg &leg) const;
    [[nodiscard]] ServiceResult availability() const;

    // 直接购票与自动兑现共用同一时刻、衔接校验和正式出票规则。只构造值，不提交库存。
    static ServiceResult checkLeg(const Train &train, const BookingLeg &leg, const QDateTime &now,
                                  int cutoffMinutes, const std::optional<StationStop> &previous);
    static ServiceResult makeOrder(const BookingRequest &request, const BookingPreview &fresh,
                                   const QDateTime &now, qint64 sequence, bool demo, Order &order);
private:
    friend class PracticePassengers;
    friend class ChangeService;
    ServiceResult plan(const BookingState &state, const BookingRequest &request, const QDateTime &now,
                       BookingPreview &output) const;
    BookingState &m_state;
    const StateDataStore &m_store;
    const SystemSettings &m_settings;
    const ServiceResult &m_status;
    Clock m_clock;
};
} // namespace rail
