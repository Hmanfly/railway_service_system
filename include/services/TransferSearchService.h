// 只读路线搜索。每次调用使用同一份车次与库存快照，所有中间状态仅在查询期间存在。
#pragma once
#include "managers/TrainManager.h"
#include "models/SystemSettings.h"
#include "services/TransferSearchTypes.h"
#include <functional>

namespace rail {
class TransferSearchService final {
public:
    explicit TransferSearchService(const TrainManager &manager, SystemSettings settings = {},
                                   std::function<QDateTime()> clock = [] { return QDateTime::currentDateTime(); });
    // 允许零次换乘。输入非法返回明确错误且不覆盖输出，合法无解返回空集合。
    [[nodiscard]] ServiceResult search(const TransferSearchQuery &query, TransferSearchResults &output,
                                       TransferSortMode mode = TransferSortMode::Arrival) const;
    // 供后台任务使用。快照不含控制器、管理器或控件指针。
    [[nodiscard]] static ServiceResult searchSnapshot(const TransferSnapshot &snapshot,
        const TransferSearchQuery &query, TransferSearchResults &output,
        TransferSortMode mode = TransferSortMode::Arrival);
private:
    const TrainManager &m_manager;
    SystemSettings m_settings;
    std::function<QDateTime()> m_clock;
};
} // namespace rail
