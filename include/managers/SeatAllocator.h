// 对区间库存的唯一读写算法。查询只接受只读值，提交必须显式传入管理器。
#pragma once

#include "common/ServiceResult.h"
#include "models/SeatAllocationPlan.h"
#include "models/SeatInventoryView.h"
#include "models/Train.h"

namespace rail {

class TrainManager;

class SeatAllocator final {
public:
    // 仅用于新装载的车次定义。已有订单占用时拒绝清空。
    [[nodiscard]] static ServiceResult initializeInventory(Train &train);
    [[nodiscard]] static bool hasReservations(const Train &train);

    // 生成不含订单原始编号的只读矩阵，沿用余票与单座位的统一判断。
    [[nodiscard]] static ServiceResult inspect(const Train &train, int from, int to,
                                               SeatClass type, SeatInventoryView &output);

    // 越界或空区间一律不可用。ignoreOrderID 仅供受控服务预检，提交路径不接受此参数。
    [[nodiscard]] static bool isSeatAvailable(const Seat &seat, int fromIndex, int toIndex,
                                              const QString &ignoreOrderID = {});
    // 成功时写入整个区间均空闲的同席物理座位数。未初始化和无余票应分别处理。
    [[nodiscard]] static ServiceResult countAvailableSeats(const Train &train, int from, int to,
                                                           SeatClass seatClass, int &count);

    // 搜索按偏好和数量筛选候选池。分配从中确定完整名单，两者均不提前锁座。
    [[nodiscard]] static ServiceResult findAvailableSeats(const Train &train, const SeatRequest &request,
                                                          QStringList &candidates);
    [[nodiscard]] static ServiceResult allocateSeats(const Train &train, const SeatRequest &request,
                                                     SeatAllocationPlan &plan);
    // 自动与手动选择使用同一组硬条件。提交前会对当前库存再检查一次。
    [[nodiscard]] static ServiceResult validateSeatSelection(const Train &train,
                                                             const SeatAllocationPlan &plan);

    // 整批处理一个订单的一个或多个区间。传 {plan} 可提交单段，失败不发布任何修改。
    [[nodiscard]] static ServiceResult reserveSeats(TrainManager &manager,
                                                    const QVector<SeatAllocationPlan> &plans,
                                                    const QString &orderID);
    [[nodiscard]] static ServiceResult releaseSeats(TrainManager &manager,
                                                    const QVector<SeatAllocationPlan> &plans,
                                                    const QString &orderID);

private:
    friend class InventoryRecoveryService;
    enum class Action { Reserve, Release };
    static ServiceResult checkRange(const Train &train, int from, int to, SeatClass type);
    static ServiceResult checkedIndices(const Train &train, const SeatAllocationPlan &plan,
                                        QVector<qsizetype> &indices, const QString &releaseOwner = {});
    // 历史订单只核对物理座位及区间，不要求今天仍然空闲。
    static ServiceResult validatePhysicalSeats(const Train &train, const SeatAllocationPlan &plan);
    static ServiceResult stage(Train &train, const SeatAllocationPlan &plan,
                               const QString &orderID, Action action);
    static ServiceResult commit(TrainManager &manager, const QVector<SeatAllocationPlan> &plans,
                                const QString &orderID, Action action);
};

} // namespace rail
