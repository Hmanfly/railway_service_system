// 换乘查询的输入与展示值。结果不含可提交的分配方案或管理器引用。
#pragma once
#include "models/ItineraryResult.h"
#include <QStringList>
#include "models/Train.h"
#include "models/SystemSettings.h"
#include <optional>
#include <atomic>
#include <memory>

namespace rail {
enum class TransferSortMode { Arrival, Duration, Fare, Transfers };

enum class TransferMode { AvailableOnly, IncludeWaitlist };
enum class RouteStatus { AVAILABLE, WAITLIST_REQUIRED, UNAVAILABLE };
enum class SearchCompletion { COMPLETE, TRUNCATED, CANCELLED };

// 预算独立于展示条数。每次检查 DFS 出边消耗一个状态，旅行时长是路线约束。
struct SearchBudget {
    qint64 maxExpandedStates = 50000;
    int searchTimeoutMs = 2000;
    int maxJourneyMinutes = 72 * 60;
    std::shared_ptr<std::atomic_bool> cancelled;
};

struct TransferSnapshot {
    QVector<Train> runs;
    SystemSettings settings;
    QDateTime now;
    qint64 revision = 0;
};

struct TransferSearchQuery {
    QString startStation;
    QString endStation;
    QDate serviceDate; // 首段实际上车日
    int passengerCount = 1;
    SeatClass seatClass = SeatClass::Second;
    std::optional<int> maxTransfers; // 未显式设置时取 SystemSettings
    std::optional<int> minTransferMinutes;
    QTime earliestDeparture{0, 0};
    SearchBudget budget{};
    TransferMode mode = TransferMode::AvailableOnly;
    bool transfersOnly = false; // 旅客中转页只看换乘，改签等场景仍可比较所有路线。
};

struct TransferRoute {
    ItineraryResult itinerary; // 复用各段、余票、单人价、全程秒数和换乘次数。
    QStringList trainNumbers;
    SeatClass seatClass = SeatClass::Second;
    int passengerCount = 0;
    RouteStatus status = RouteStatus::UNAVAILABLE;
    QVector<RouteStatus> legStatus;
    QDateTime waitDeadline; // 查询时预估，入队时由截止服务重算。
    Money groupFare = 0; // 全员合计，整数分。
};

struct TransferSearchResults {
    QVector<TransferRoute> routes;
    bool limitReached = false; // 仅表示显示条数被限制。
    qsizetype matchCount = 0;
    qint64 expandedStates = 0;
    SearchCompletion completion = SearchCompletion::COMPLETE;
};
} // namespace rail
