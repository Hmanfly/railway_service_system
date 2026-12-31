// 比较包含日期和时区的完整时间点，跨午夜时无需手工调整日期。
#include "services/DeadlineService.h"

namespace rail {
using Code = ServiceResult::Code;

ServiceResult DeadlineService::calculateDeadline(const QDateTime &created, const QDateTime &departure,
                                                  const SystemSettings &settings, QDateTime &deadline)
{
    if (!created.isValid() || !departure.isValid() || settings.maxWaitMinutes <= 0
        || settings.departureCutoffMinutes < 0)
        return {Code::InvalidData, "候补时刻或等待配置无效"};
    const auto waitEnd = created.addSecs(qint64(settings.maxWaitMinutes) * 60);
    const auto cutoff = departureCutoff(departure,settings);
    if (!waitEnd.isValid() || !cutoff.isValid() || cutoff <= created || waitEnd <= created)
        return {Code::CutoffPassed, "已到首段发车截止时间，无法加入候补"};
    deadline = qMin(waitEnd, cutoff);
    return {Code::Success, {}};
}

bool DeadlineService::isExpired(const WaitOrder &order, const QDateTime &now)
{
    return now.isValid() && order.deadline.isValid() && now >= order.deadline;
}

ServiceResult DeadlineService::expireWaitOrder(WaitlistManager &manager, const QString &id, const QDateTime &now)
{
    const auto item = manager.findWaitOrder(id);
    if (!item || !isExpired(*item, now)) return {Code::InvalidData, "候补不存在或尚未到期"};
    return manager.markExpired(id, now);
}

ServiceResult DeadlineService::expireDueOrders(WaitlistManager &manager, const QDateTime &now, QStringList &expired)
{
    if (!now.isValid()) return {Code::InvalidData, "时钟无效"};
    expired.clear();
    for (const auto &item : manager.getWaitingOrders()) {
        if (!isExpired(item, now)) continue;
        if (auto result = expireWaitOrder(manager, item.waitID, now); !result.ok()) return result;
        expired.append(item.waitID);
    }
    return {Code::Success, {}};
}
} // namespace rail
