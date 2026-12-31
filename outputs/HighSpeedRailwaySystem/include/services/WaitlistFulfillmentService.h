// 一次调度只发布一份完整结果。轨迹来自分配器，供只读界面在提交之后回放。
#pragma once
#include "services/BookingService.h"

namespace rail {
struct WaitAttempt {
    qint64 sequence = 0;
    int people = 0;
    QString waitID;
    QStringList steps;
    QString result;
    QString orderID;
};
struct ScanReport {
    QStringList events;
    QStringList expired;
    QVector<WaitAttempt> attempts;
    qint64 revision = 0;
};

class WaitlistFulfillmentService final {
public:
    WaitlistFulfillmentService(BookingState &state, const StateDataStore &store, BookingService::Clock clock, SystemSettings settings = {});
    // startup 在冷启动时强制扫描。无事件且无人到期的普通轮询不产生修订。
    // 失败不发布轨迹、库存或订单，下一轮仍可读取原事件。
    [[nodiscard]] ServiceResult process(bool startup, ScanReport &output);

private:
    BookingState &m_state;
    const StateDataStore &m_store;
    BookingService::Clock m_clock;
    SystemSettings m_settings;
};
} // namespace rail
