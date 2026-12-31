// 内置线路按运行日生成；乘客和候补由独立的票务事务补充。
#include "infrastructure/ApplicationController.h"
#include "DemoDataset.h"
#include <QSet>
#include <algorithm>

namespace rail {
namespace {
using Code = ServiceResult::Code;

// 把去程时间轴按运行日 18:00 镜像生成返程。
// 到、发互换并反转区间票价，保证每段行驶时长、停站时长与原线路一致。
Train returnTrip(const Train &source)
{
    Train result = source;
    auto pivot = source.stations.first().departureTime;
    pivot.setTime(QTime(18, 0));
    const auto mirror = [pivot](QDateTime time) {
        return time.isValid() ? pivot.addSecs(time.secsTo(pivot)) : QDateTime{};
    };
    std::reverse(result.stations.begin(), result.stations.end());
    std::reverse(result.segmentFares.begin(), result.segmentFares.end());
    for (auto &stop : result.stations) {
        std::swap(stop.arrivalTime, stop.departureTime);
        stop.arrivalTime = mirror(stop.arrivalTime);
        stop.departureTime = mirror(stop.departureTime);
    }
    result.trainNumber = source.trainNumber.left(1) +
                         QString::number(source.trainNumber.mid(1).toInt() + 100);
    return result;
}


// 静态模板和实际占用分开。完整模板也用来识别用户修改过的车次。
ServiceResult generate(QDate start, int days, QVector<Train> &runs)
{
    QVector<Train> templates;
    if (auto status = demo::readTemplates(templates); !status.ok()) return status;
    QSet<QString> scheduled;
    // 每个自然日只用一份同号模板。确定性编号防止再次排班覆盖用户修改过的实例。
    for (int day = 0; day < days; ++day) {
        const auto date = start.addDays(day);
        for (const auto &source : templates) {
            for (const auto &plan : {source, returnTrip(source)}) {
                const auto key = plan.trainNumber + date.toString(Qt::ISODate);
                if (scheduled.contains(key)) continue;
                Train run;
                if (auto check = TrainAdminService::copyPlan(plan, date, run); !check.ok()) return check;
                run.runID = "SIM-" + run.trainNumber + "-" + date.toString("yyyyMMdd");
                runs.append(run);
                scheduled.insert(key);
            }
        }
    }
    return {Code::Success, {}};
}

ServiceResult missingPlans(const TrainManager &trains, const QVector<Train> &plans, AdminRequest &request)
{
    AdminRequest result{AdminAction::Import, {}, {}, true};
    QSet<QString> scheduled, ids;
    for (const auto &run : trains.getAllTrains()) {
        scheduled.insert(run.trainNumber + run.serviceDate.toString(Qt::ISODate));
        ids.insert(run.runID);
    }
    for (const auto &run : plans) {
        if (!ids.contains(run.runID) && !scheduled.contains(run.trainNumber + run.serviceDate.toString(Qt::ISODate)))
            result.definitions.append(run);
    }
    if (result.definitions.isEmpty())
        return {Code::DuplicateID, "所选七天已有全部模拟班次，请选择其他日期。"};
    request = std::move(result);
    return {Code::Success, {}};
}

} // namespace

ServiceResult ApplicationController::practicePlans(QDate start, AdminRequest &request) const
{
    if (!m_practice || !start.isValid())
        return {Code::InvalidQuery, "仅可在自由练习区补充模拟班次"};
    QVector<Train> plans;
    if (auto status = generate(start, 7, plans); !status.ok()) return status;
    return missingPlans(m_state.trains, plans, request);
}

void ApplicationController::initializePassengerSchedule()
{
    if (m_demo) return;
    const QDate first(2026, 12, 15), last(2026, 12, 31);
    const auto today = now().toOffsetFromUtc(28800).date();
    // 区间之外的新目录仍保留从今天起的七天班次。
    if (today < first || today > last) {
        initializePractice();
        if (!m_trainStatus.ok()) return;
    } else {
        m_practice = true;
        const QDir dir(dataDirectory());
        const bool fresh = !dir.exists() || dir.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        initialize();
        if (!m_trainStatus.ok() && !(fresh && m_trainStatus.code == Code::NotFound)) return;
    }

    // 成交记录即一次性导入标记。即使全部退票或改签，原请求键依然保留。
    for (const auto &order : m_state.orders.getAllOrders())
        if (order.idempotencyKey.startsWith("practice-dec26-")) return;

    QVector<Train> plans;
    auto status = generate(first, int(first.daysTo(last)) + 1, plans);
    if (status.ok()) {
        AdminRequest request;
        AdminPreview preview;
        status = missingPlans(m_state.trains, plans, request);
        if (status.code == Code::DuplicateID) status = {Code::Success, {}};
        else if (status.ok()) {
            status = admin().preview(request, preview);
            if (status.ok()) status = admin().commit(request, preview);
        }
    }
    if (status.ok()) status = populateDecember(plans);
    if (!status.ok()) {
        m_trainStatus = m_scheduleStatus = status;
    }
}

void ApplicationController::initializePractice()
{
    if (m_demo) return;
    m_practice = true;
    const QDir directory(dataDirectory());
    const bool fresh = !directory.exists() || directory.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    initialize();
    if (!fresh || m_trainStatus.code != Code::NotFound) return;

    // 仅首用空目录排班。维护事务会在锁内复核目录版本，失败时不覆盖文件。
    AdminRequest request;
    AdminPreview preview;
    auto status = practicePlans(now().toOffsetFromUtc(28800).date(), request);
    if (status.ok()) status = admin().preview(request, preview);
    if (status.ok()) status = admin().commit(request, preview);
    if (!status.ok()) {
        m_trainStatus = status;
        m_scheduleStatus = status;
    }
}
} // namespace rail
