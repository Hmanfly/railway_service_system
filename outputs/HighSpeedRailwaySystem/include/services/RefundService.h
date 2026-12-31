// 整单退票。调用者只提供身份与请求键，行程、金额和座位只从成交订单取得。
#pragma once

#include "infrastructure/StateDataStore.h"
#include "models/InventoryChangeEvent.h"
#include "models/SeatInventoryView.h"
#include <functional>
#include <optional>

namespace rail {
struct RefundRequest {
    QString orderID;
    QString phoneNumber;
    QString idempotencyKey;
};

// 界面只回传版本及请求绑定信息，不能指定要释放的座位。
struct RefundConfirmation {
    qint64 revision = 0;
    QByteArray digest;
    QByteArray trainDigest;
    QString orderID;
    QString requestKey;
};

struct RefundImpact {
    SeatInventoryView before;
    SeatInventoryView after;
};

struct RefundPreview {
    Order original;
    Money refundAmount = 0;
    qint64 releasedCells = 0;
    qint64 msecsUntilDeparture = 0; // 仅用于提醒界面到期复核，不能用作提交依据。
    QVector<RefundImpact> impacts; // 与原订单行程一一对应。
    RefundConfirmation confirmation;
    bool eligible = false;
    QString reason;
};

struct RefundResult {
    bool success = false;
    bool duplicate = false;
    RefundRecord record;
    std::optional<OrderStatus> status;
    QString message;
};

class RefundService final {
public:
    using Clock = std::function<QDateTime()>;
    using Listener = std::function<void(const InventoryChangeEvent &)>;
    RefundService(BookingState &state, const StateDataStore &store, const ServiceResult &status,
                  Clock clock, Listener listener = {});

    // 只读检查。失败时清除预览中的身份信息，仅返回原因。发车时刻本身已不可退。
    [[nodiscard]] ServiceResult validateRefundRequest(const RefundRequest &request) const;
    [[nodiscard]] ServiceResult previewRefund(const RefundRequest &request, RefundPreview &output) const;
    // 界面须传入已查看的版本。无预览的服务调用仍在锁内重新核验身份、时钟和库存。
    [[nodiscard]] ServiceResult refundOrder(const RefundRequest &request, RefundResult &output,
                                            const RefundConfirmation *confirmed = nullptr);
    // 手机号不符、未退票、旧版无明细或状态已过期均不交付凭证。
    [[nodiscard]] std::optional<RefundRecord> findRefundRecord(const QString &orderID,
                                                              const QString &phone) const;

private:
    ServiceResult simulate(const RefundRequest &request, RefundPreview &preview) const;
    static ServiceResult verifyRelease(const BookingState &before, const BookingState &after,
                                       const Order &order);

    BookingState &m_state;
    const StateDataStore &m_store;
    const ServiceResult &m_status;
    Clock m_clock;
    Listener m_listener;
};
} // namespace rail
