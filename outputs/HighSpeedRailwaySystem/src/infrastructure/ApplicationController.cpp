// 先完整构建候选管理器，再一次性交接所有权，防止半份文件污染运行中的车次链。
#include "JournalMirror.h"
#include "infrastructure/ApplicationController.h"
#include "DemoDataset.h"
#include "services/DeadlineService.h"
#include "managers/SeatAllocator.h"
#include "services/BookingTransactionService.h"
#include "services/TransferSearchService.h"
#include <QLockFile>
#include <QCoreApplication>
#include <QElapsedTimer>

#include <QSet>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <utility>

namespace rail {
using Code = ServiceResult::Code;

ApplicationController::ApplicationController(const QString &dataDirectory, BookingService::Clock clock,
                                             StateDataStore::FileFactory factory)
    : m_store(dataDirectory), m_stateStore(dataDirectory, false, std::move(factory)),
      m_clock(clock ? std::move(clock) : [] { return QDateTime::currentDateTime(); })
{
    // 业务服务在释放写锁后才返回。用轻量修订观察通知其他打开的页面，不参与调度。
    auto *watch=new QTimer(this);
    connect(watch,&QTimer::timeout,this,[this,last=qint64(0)]() mutable {
        if (last!=revision()) { last=revision();emit recordsChanged(); }
    });
    if (QCoreApplication::instance()) watch->start(400);
    m_scheduler.setInterval(5000);
    connect(&m_scheduler, &QTimer::timeout, this, [this] {
        // 冷启动恰逢另一进程持锁时自动重试。损坏或外部替换仍需显式核对。
        if (m_trainStatus.code == Code::Locked) {
            if (reloadTrains().ok()) (void)processWaitlist(true);
            emit waitlistChanged();
        } else if (m_trainStatus.ok()) {
            if (auto status=m_stateStore.checkCurrent(m_state); !status.ok()) {
                m_trainStatus=status;
                emit plansChanged();
            } else (void)processWaitlist();
        }
    });
}

BackupService ApplicationController::backups()
{
    return BackupService(m_state,m_stateStore,[this](const SystemSettings &settings,bool preferences){
        if (preferences) {
            m_settings=settings;
            m_settingsStatus={Code::Success,"已恢复本地设置"};
            emit preferencesChanged();
        } else {
            m_trainStatus={Code::Success,"备份恢复完成，已重建库存"};
            m_scheduleStatus=m_trainStatus;
            m_startupPending=true;
            if (!m_scheduler.isActive()) m_scheduler.start();
            emit plansChanged();
            emit waitlistChanged();
        }
    });
}

ServiceResult ApplicationController::syncJournal() const
{
    QLockFile lock(m_stateStore.lockPath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) return {ServiceResult::Code::Locked,"目录正在使用"};
    if (auto check=m_stateStore.checkCurrent(m_state); !check.ok()) return check;
    QJsonArray history;
    QVector<Train> plans;
    if (auto result=JsonDataStore::readPlans(QDir(dataDirectory()).filePath("trains.json"),plans,nullptr,&history); !result.ok()) return result;
    return appendProjection(QDir(dataDirectory()),m_state.journal,history);
}

TrainAdminService ApplicationController::admin()
{
    return TrainAdminService(m_state,m_stateStore,m_clock,[this]{
        m_trainStatus={Code::Success,QString("已保存 %1 个运行实例").arg(trainCount())};
        m_scheduleStatus=m_trainStatus;
        if (!m_scheduler.isActive()) m_scheduler.start();
        emit plansChanged();
    });
}

BookingService ApplicationController::bookings()
{
    return BookingService(m_state, m_stateStore, m_settings, m_trainStatus, m_clock);
}

ChangeService ApplicationController::changes()
{
    return ChangeService(m_state,m_stateStore,m_settings,m_trainStatus,m_clock,[this](const InventoryChangeEvent &event) {
        emit releaseCommitted();
        if (m_listener) m_listener(event);
    });
}

RefundService ApplicationController::refunds()
{
    return RefundService(m_state, m_stateStore, m_trainStatus, m_clock, [this](const InventoryChangeEvent &event) {
        emit releaseCommitted();
        if (m_listener) m_listener(event);
    });
}

void ApplicationController::setInventoryChangeListener(RefundService::Listener listener)
{
    m_listener = std::move(listener);
}

ApplicationController ApplicationController::courseDemo(bool animationEnabled)
{
    return ApplicationController(std::make_unique<QTemporaryDir>(), animationEnabled);
}

ApplicationController::ApplicationController(std::unique_ptr<QTemporaryDir> directory, bool animationEnabled,bool analytics)
    : ApplicationController(directory->path())
{
    m_demo = true;
    if (!directory->isValid()) {
        m_trainStatus = {Code::WriteError, "无法建立演示临时目录"};
        return;
    }
    QElapsedTimer elapsed;
    elapsed.start();
    const auto start = QDateTime::fromString("2026-12-19T09:00:00+08:00", Qt::ISODate).addDays(analytics?1:0);
    m_clock = [start, elapsed] { return start.addMSecs(elapsed.elapsed()); };
    m_demoDirectory = std::move(directory);
    m_stateStore = StateDataStore(dataDirectory(), true);
    m_trainStatus = demo::install(dataDirectory());
    if (m_trainStatus.ok()) initialize();
    if (analytics && m_trainStatus.ok()) {
        if (auto status=seedStatistics(); !status.ok()) m_trainStatus=status;
        else (void)reloadTrains(); // 演示已通过事务迁移，重新读取以验证数据并更新版本提示。
    }
    m_settings.animationEnabled = animationEnabled;
}

QStringList ApplicationController::demoJourney() const
{
    QFile file(":/demo/wait-passengers.json");
    if (!m_demo || !file.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(file.readAll()).object()["journey"].toVariant().toStringList();
}

QPair<QStringList, QString> ApplicationController::demoPassengers(int group) const
{
    if (!m_demo) return {};
    QFile file(":/demo/wait-passengers.json");
    if (!file.open(QIODevice::ReadOnly)) return {};
    const auto groups = QJsonDocument::fromJson(file.readAll()).object()["groups"].toArray();
    if (group < 0 || group >= groups.size()) return {};
    const auto sample = groups.at(group).toObject();
    QStringList names;
    for (const auto &name : sample["names"].toArray()) names.append(name.toString());
    return {names, sample["phone"].toString()};
}

WaitlistService ApplicationController::waitlist()
{
    return WaitlistService(m_state, m_stateStore, m_settings, m_scheduleStatus, m_clock);
}

QVector<OperationLogRecord> ApplicationController::logs(std::optional<OperationType> type,
                                                        const QString &keyword, bool newest) const
{
    return OperationLogService::query(m_state.journal, type, keyword, newest);
}

ServiceResult ApplicationController::processWaitlist(bool startup)
{
    if (!m_trainStatus.ok()) return m_scheduleStatus = m_trainStatus;
    m_startupPending = startup || m_startupPending;
    ScanReport report;
    const bool wasReady = m_scheduleStatus.ok();
    m_scheduleStatus = WaitlistFulfillmentService(m_state, m_stateStore, m_clock, m_settings).process(m_startupPending, report);
    if (m_scheduleStatus.ok()) m_startupPending = false;
    const bool changed = report.revision > 0;
    if (changed) m_lastScan = std::move(report);
    if (changed || wasReady != m_scheduleStatus.ok()) emit waitlistChanged();
    return m_scheduleStatus;
}

void ApplicationController::initialize()
{
    m_settingsStatus = m_store.loadSettings(m_settings);
    m_scheduler.stop();
    if (reloadTrains().ok()) (void)processWaitlist(true);
    if (QCoreApplication::instance()) m_scheduler.start();
}

ServiceResult ApplicationController::reloadTrains()
{
    m_trainStatus = BookingTransactionService(m_state, m_stateStore).restore();
    m_scheduleStatus = m_trainStatus;
    emit plansChanged();
    return m_trainStatus;
}

ServiceResult ApplicationController::saveTrains()
{
    if (m_demo)
        return {Code::WriteError, "课程演示数据只读"};
    if (m_state.revision > 0)
        return {Code::InUse, "已有订单，已阻止直接替换车次定义"};
    if (!QDir(dataDirectory()).mkpath("."))
        return {Code::WriteError, "无法创建车次目录"};
    QLockFile lock(m_stateStore.lockPath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock())
        return {Code::Locked, "订单文件正在使用"};
    if (auto status = m_store.checkOrderState(); !status.ok())
        return status;
    // 首次可主动建立文件。损坏、读失败或不兼容时必须先修复并重新加载。
    if (!m_trainStatus.ok() && m_trainStatus.code != Code::NotFound)
        return m_trainStatus;
    const auto result = m_store.saveTrains(m_state.trains.getAllTrains());
    if (result.ok()) {
        QVector<Train> saved;
        if (auto check = m_store.loadTrains(saved, m_state.trainDigest); !check.ok())
            return check;
        m_trainStatus = {Code::Success, QString("已保存 %1 个车次实例").arg(trainCount())};
    }
    return result;
}

ServiceResult ApplicationController::saveSettings(const SystemSettings &candidate)
{
    if (m_demo)
        return {Code::WriteError, "课程演示数据只读"};
    // 写盘成功才应用新值，写入失败时保持界面和内存原有偏好。
    if (!QDir().mkpath(dataDirectory())) return {Code::WriteError,"无法创建设置目录"};
    QLockFile lock(m_stateStore.lockPath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) return {Code::Locked,"目录正在使用，设置未保存"};
    const auto result = m_store.saveSettings(candidate);
    if (result.ok()) {
        m_settings = candidate;
        m_settingsStatus = result;
        lock.unlock();
        emit preferencesChanged();
    }
    return result;
}

QStringList ApplicationController::stationNames() const
{
    QSet<QString> seen;
    QStringList stations;
    for (const auto &train : m_state.trains.getAllTrains()) {
        for (const auto &stop : train.stations) {
            if (!seen.contains(stop.stationName)) {
                seen.insert(stop.stationName);
                stations.append(stop.stationName);
            }
        }
    }
    return stations;
}

TrainSearchQuery ApplicationController::suggestedQuery() const
{
    // 不同线路可能完全不相交，首次检索的两端和席别须来自同一趟车。
    const auto trains = m_state.trains.getAllTrains();
    if (trains.isEmpty())
        return {};
    // 练习区保留历史班次，优先推荐仍可出发的完整线路。
    const Train *suggestion = &trains.first();
    if (m_practice) {
        const auto current = now();
        for (const auto &run : trains) {
            if (!run.stations.isEmpty() && DeadlineService::departureCutoff(
                    run.stations.first().departureTime, m_settings) > current) {
                suggestion = &run;
                break;
            }
        }
    }
    const auto &first = *suggestion;
    if (first.stations.size() < 2 || first.segmentFares.isEmpty() || first.segmentFares.first().isEmpty())
        return {};
    return {first.stations.first().stationName, first.stations.last().stationName,
            first.serviceDate, first.segmentFares.first().firstKey()};
}

ServiceResult ApplicationController::inventoryStatus() const
{
    if (!m_trainStatus.ok())
        return m_trainStatus;
    const auto current = m_stateStore.checkCurrent(m_state);
    if (!current.ok())
        return {Code::InventoryUnavailable, current.message};
    return current;
}

ServiceResult ApplicationController::inventory(const QString &runID, int from, int to, SeatClass type,
                                                SeatInventoryView &output) const
{
    if (auto status = inventoryStatus(); !status.ok())
        return status;
    const auto train = m_state.trains.findTrain(runID);
    if (!train)
        return {Code::NotFound, "找不到运行实例 " + runID};
    return SeatAllocator::inspect(*train, from, to, type, output);
}

// 与直达查询共用库存新鲜度检查。查询不持有写锁，不推进任何票务修订。
ServiceResult ApplicationController::transferSnapshot(TransferSnapshot &snapshot) const
{
    if (auto status = inventoryStatus(); !status.ok()) return status;
    snapshot = {m_state.trains.getAllTrains(), m_settings, now(), m_state.revision};
    return {Code::Success, {}};
}

ServiceResult ApplicationController::searchTransfers(const TransferSearchQuery &query, TransferSearchResults &output,
                                                      TransferSortMode mode) const
{
    TransferSnapshot snapshot;
    if (auto status = transferSnapshot(snapshot); !status.ok()) return status;
    return TransferSearchService::searchSnapshot(snapshot, query, output, mode);
}

ServiceResult ApplicationController::search(const TrainSearchQuery &query, TrainSortMode mode,
                                             QVector<TrainSearchResult> &output) const
{
    if (auto status = inventoryStatus(); !status.ok())
        return status;
    TrainSearchService::IntervalFilter filter;
    if (query.openForSaleOnly) {
        filter = [this, time=now()](const Train &train, int from, int, SeatClass) {
            return DeadlineService::departureCutoff(train.stations.at(from).departureTime, m_settings) > time;
        };
    }
    const auto result = TrainSearchService(m_state.trains, filter).searchDirectTrains(query, output, mode);
    // 先对全部命中项稳定排序，再限制显示条数，否则会遗漏更早或更便宜的车次。
    if (result.ok() && output.size() > m_settings.maxSearchResults)
        output.resize(m_settings.maxSearchResults);
    return result;
}

} // namespace rail

// 仅在控制器线程采集。事务在同一线程同步交换，采集期间不派发事件。
rail::ServiceResult rail::ApplicationController::statisticsSnapshot(StatisticsSnapshot &out) const
{
    if (auto status=inventoryStatus(); !status.ok()) return status;
    out={m_state.trains.getAllTrains(),m_state.orders.getAllOrders(),m_state.waitlist.getAllOrders(),
         m_state.journal.logs,now(),revision(),isDemo()};
    return {ServiceResult::Code::Success,{}};
}
