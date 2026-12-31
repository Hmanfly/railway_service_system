// 所有时刻由调用方注入。仅修改事务内的候选管理器，不持有文件和定时器。
#pragma once
#include "managers/WaitlistManager.h"
#include "models/SystemSettings.h"

namespace rail {
class DeadlineService final {
public:
    // 改签按实际首段发车截止，不套用候补最长等待。
    static QDateTime departureCutoff(const QDateTime &departure, const SystemSettings &settings)
    {
        return departure.addSecs(-60LL * settings.departureCutoffMinutes);
    }
    // 早者为准。已到发车截止点、不合法的时间或配置返回失败，O(1)。
    [[nodiscard]] static ServiceResult calculateDeadline(const QDateTime &created, const QDateTime &departure,
                                                         const SystemSettings &settings, QDateTime &deadline);
    [[nodiscard]] static bool isExpired(const WaitOrder &order, const QDateTime &now);
    static ServiceResult expireWaitOrder(WaitlistManager &manager, const QString &id, const QDateTime &now);
    // 返回本次移出队列的 ID，供同一事务追加日志。w 个活动节点、k 项到期，O(w + kw)。
    static ServiceResult expireDueOrders(WaitlistManager &manager, const QDateTime &now, QStringList &expired);
};
} // namespace rail
