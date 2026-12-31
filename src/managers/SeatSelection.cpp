// 只读选座。硬条件先行，严格偏好优先，最后在候选池内尽量安排同行人靠近。
#include "managers/SeatAllocator.h"

#include <QMap>
#include <QSet>
#include <limits>
#include <utility>

namespace rail {
namespace {
using Code = ServiceResult::Code;
using Row = QMap<QString, const Seat *>;
using Rows = QMap<std::pair<int, int>, Row>;

bool preferred(const Seat &seat, const SeatPreference &preference)
{
    return (!preference.preferredCarriage || *preference.preferredCarriage == seat.carriageNumber)
           && (!preference.seatPosition || *preference.seatPosition == seat.seatPosition);
}

// v1 无邻接边。仅对约定布局中同车厢同排、标签与物理位置都吻合的座位认定邻接。
// 过道两侧分别成组，未知布局退回同排规则。seatID 不参与物理距离判断。
bool matchesLayout(const Seat &seat)
{
    const auto &label = seat.seatLabel;
    if (label == "A" || label == "F")
        return seat.seatPosition == SeatPosition::Window;
    if (label == "B")
        return seat.seatClass == SeatClass::Second && seat.seatPosition == SeatPosition::Middle;
    return (label == "C" || label == "D") && seat.seatPosition == SeatPosition::Aisle;
}

QStringList adjacent(const Row &row, SeatClass type, int count, const QSet<QString> &required)
{
    if (count > 3 || count < 2)
        return {};
    const QStringList blocks = type == SeatClass::Second ? QStringList{"ABC", "DF"}
                              : type == SeatClass::First ? QStringList{"AC", "DF"}
                                                         : QStringList{"AC"};
    for (const auto &block : blocks) {
        QStringList consecutive;
        for (const auto &label : block) {
            const auto *seat = row.value(QString(label));
            if (!seat || !matchesLayout(*seat)) {
                consecutive.clear();
                continue;
            }
            consecutive.append(seat->seatID);
            if (consecutive.size() == count) {
                int matches = 0;
                for (const auto &id : std::as_const(consecutive))
                    matches += required.contains(id);
                if (matches == required.size())
                    return consecutive;
                consecutive.removeFirst();
            }
        }
    }
    return {};
}

// 有序表保证即便文件给出的座位顺序不同，也按车厢、排号、座位标签确定平局。
QStringList closeGroup(const Rows &rows, SeatClass type, int count, const QSet<QString> &required, bool &neighbors)
{
    QVector<const Seat *> ordered;
    for (const auto &row : rows) {
        const auto group = adjacent(row, type, count, required);
        if (!group.isEmpty()) {
            neighbors = true;
            return group;
        }
        for (const auto *seat : row)
            ordered.append(seat);
    }

    // 若允许放宽且严格匹配不足，保留全部严格匹配者。滑动窗口只尝试包含这些人的组合。
    // 同车厢窗口的最小排距即最紧凑的一组，跨度为零时同排。相同跨度保留物理顺序较早者。
    qsizetype start = -1;
    int shortest = std::numeric_limits<int>::max();
    int matches = 0;
    for (qsizetype end = 0; end < ordered.size(); ++end) {
        matches += required.contains(ordered[end]->seatID);
        if (end >= count)
            matches -= required.contains(ordered[end - count]->seatID);
        if (end + 1 < count || matches != required.size())
            continue;
        const auto *first = ordered[end + 1 - count];
        const auto *last = ordered[end];
        if (first->carriageNumber != last->carriageNumber)
            continue;
        const int distance = last->rowNumber - first->rowNumber;
        if (distance < shortest) {
            start = end + 1 - count;
            shortest = distance;
        }
    }
    QStringList ids;
    if (start >= 0) {
        for (qsizetype i = start; i < start + count; ++i)
            ids.append(ordered[i]->seatID);
    } else {
        // 无法整组集中时，先保留原偏好，再按固定物理顺序补足。
        for (const auto *seat : std::as_const(ordered)) {
            if (required.contains(seat->seatID))
                ids.append(seat->seatID);
        }
        for (const auto *seat : std::as_const(ordered)) {
            if (ids.size() == count)
                break;
            if (!required.contains(seat->seatID))
                ids.append(seat->seatID);
        }
    }
    return ids;
}

} // namespace

ServiceResult SeatAllocator::findAvailableSeats(const Train &train, const SeatRequest &request,
                                                QStringList &candidates)
{
    const auto &preference = request.preference;
    const auto type = preference.seatClass;
    const auto position = preference.seatPosition;
    if (request.passengerCount <= 0 || preference.preferredCarriage.value_or(1) <= 0)
        return {Code::InvalidQuery, "乘车人数与指定车厢号必须为正整数"};
    if (position && *position != SeatPosition::Window && *position != SeatPosition::Aisle
        && *position != SeatPosition::Middle)
        return {Code::InvalidQuery, "未知的座位位置偏好"};
    if (auto check = checkRange(train, request.fromIndex, request.toIndex, type); !check.ok())
        return check;

    QStringList strict;
    QStringList alternatives;
    for (const auto &seat : train.seats) {
        if (seat.seatClass != type || !isSeatAvailable(seat, request.fromIndex, request.toIndex))
            continue;
        if (preferred(seat, preference))
            strict.append(seat.seatID);
        else if (preference.allowFallback)
            alternatives.append(seat.seatID);
    }
    if (strict.size() < request.passengerCount)
        strict.append(alternatives);
    if (strict.size() < request.passengerCount)
        return {Code::InsufficientSeats, "所选席别、区间及偏好下没有足够座位"};
    candidates = std::move(strict);
    return {Code::Success, {}};
}

ServiceResult SeatAllocator::allocateSeats(const Train &train, const SeatRequest &request,
                                           SeatAllocationPlan &plan)
{
    QStringList candidates;
    if (auto found = findAvailableSeats(train, request, candidates); !found.ok())
        return found;
    const QSet<QString> available(candidates.cbegin(), candidates.cend());
    Rows rows;
    QSet<QString> required;
    for (const auto &seat : train.seats) {
        if (!available.contains(seat.seatID))
            continue;
        const auto location = std::make_pair(seat.carriageNumber, seat.rowNumber);
        rows[location].insert(seat.seatLabel, &seat);
        if (preferred(seat, request.preference))
            required.insert(seat.seatID);
    }

    // 足够时，搜索结果已经全部满足原偏好。只有候选不足且允许放宽时才混入同席备选。
    const int count = request.passengerCount;
    const auto type = request.preference.seatClass;
    const bool exact = required.size() >= count;
    if (exact)
        required.clear();
    bool neighbors = false;
    const auto selected = closeGroup(rows, type, count, required, neighbors);
    SeatAllocationPlan candidate{train.runID, request.fromIndex, request.toIndex, type, count,
                                 selected, exact, exact ? "已满足全部偏好" : "经允许放宽位置或车厢偏好，席别不变"};
    if (count > 1)
        candidate.explanation += neighbors ? " · 同排邻座" : " · 未能全员连座，已优先安排近座";
    if (auto check = validateSeatSelection(train, candidate); !check.ok())
        return check;
    plan = std::move(candidate);
    return {Code::Success, plan.explanation};
}

} // namespace rail
