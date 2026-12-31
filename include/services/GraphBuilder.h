// 为本次查询的车次快照和席别建立完整区间图，不读取文件、不修改车次。
#pragma once
#include "managers/TrainManager.h"
#include "structures/StationGraph.h"
#include <functional>

namespace rail {
class GraphBuilder final {
public:
    // 只读快照来自 TrainManager::getAllTrains。失败时保留原图，空快照产生空图。
    [[nodiscard]] static ServiceResult build(const QVector<Train> &runs, SeatClass type, StationGraph &output,
                                              const std::function<bool()> &stop = {});
    [[nodiscard]] static ServiceResult build(const TrainManager &manager, SeatClass type, StationGraph &output);
};
} // namespace rail
