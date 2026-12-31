// 协调启动、快照交换、设置提交和查询。管理器及服务不接触文件路径。
#pragma once

#include "infrastructure/JsonDataStore.h"
#include "models/SeatInventoryView.h"
#include "services/TrainSearchService.h"
#include "services/TransferSearchTypes.h"

#include "services/BookingService.h"
#include "services/ChangeService.h"
#include "services/RefundService.h"
#include "services/WaitlistFulfillmentService.h"
#include "services/WaitlistService.h"
#include "services/OperationLogService.h"
#include "services/StatisticsTypes.h"
#include "services/TrainAdminService.h"
#include "infrastructure/BackupService.h"
#include <QTimer>
#include <QStringList>
#include <QTemporaryDir>

namespace rail {

class ApplicationController : public QObject {
    Q_OBJECT
public:
    explicit ApplicationController(const QString &dataDirectory, BookingService::Clock clock = {},
                                   StateDataStore::FileFactory factory = {});
    [[nodiscard]] TrainAdminService admin();
    QByteArray trainDigest() const { return m_state.trainDigest; }
    [[nodiscard]] BookingService bookings();
    [[nodiscard]] ChangeService changes();
    [[nodiscard]] RefundService refunds();
    [[nodiscard]] WaitlistService waitlist();
    [[nodiscard]] ServiceResult processWaitlist(bool startup = false);
    [[nodiscard]] const ScanReport &lastScan() const { return m_lastScan; }
    [[nodiscard]] const ServiceResult &schedulerStatus() const { return m_scheduleStatus; }
    [[nodiscard]] int pendingCount() const { return int(m_state.journal.pending.size()); }
    [[nodiscard]] QDateTime now() const { return m_clock(); }
    [[nodiscard]] QVector<OperationLogRecord> logs(std::optional<OperationType> type = {},
                                         const QString &keyword = {}, bool newest = true) const;
    void setInventoryChangeListener(RefundService::Listener listener);
    [[nodiscard]] std::size_t orderCount() const { return m_state.orders.getOrderCount(); }
    [[nodiscard]] qint64 revision() const { return m_state.revision; }
    // 仅由明确的演示入口构造，生命周期及数据源与正式控制器隔离。
    [[nodiscard]] static ApplicationController courseDemo(bool animationEnabled = true);
    [[nodiscard]] static ApplicationController statisticsDemo(bool animate=true);
    // 仅演示模式可用。显式填入表单，不创建订单。
    [[nodiscard]] QPair<QStringList, QString> demoPassengers(int group) const;
    [[nodiscard]] QStringList demoJourney() const;
    [[nodiscard]] bool isDemo() const { return m_demo; }

    // 车次与偏好独立初始化，调用方分别检查状态。重载失败不撤销此前的有效快照。
    BackupService backups();
    ServiceResult syncJournal() const;
    void initialize();
    // 只用于独立持久练习目录。普通目录始终由 initialize 加载，禁止自动填充。
    void initializePractice();
    void initializePassengerSchedule();
    bool isPractice() const { return m_practice; }
    [[nodiscard]] ServiceResult practicePlans(QDate start, AdminRequest &request) const;
    [[nodiscard]] ServiceResult reloadTrains();
    [[nodiscard]] ServiceResult saveTrains();
    [[nodiscard]] ServiceResult saveSettings(const SystemSettings &candidate);

    [[nodiscard]] const ServiceResult &trainStatus() const { return m_trainStatus; }
    [[nodiscard]] const ServiceResult &settingsStatus() const { return m_settingsStatus; }
    [[nodiscard]] const SystemSettings &settings() const { return m_settings; }
    [[nodiscard]] QString dataDirectory() const { return m_store.directory(); }

    // 供程序组装、管理操作与测试使用。界面通过下方的查询接口读取投影。
    [[nodiscard]] TrainManager &trainManager() { return m_state.trains; }
    [[nodiscard]] std::size_t trainCount() const { return m_state.trains.getTrainCount(); }
    [[nodiscard]] QStringList stationNames() const;
    [[nodiscard]] TrainSearchQuery suggestedQuery() const;
    [[nodiscard]] ServiceResult directOffer(const QString &id, int from, int to, SeatClass type,
                                             int count, TransferRoute &out) const;
    [[nodiscard]] ServiceResult inventory(const QString &runID, int from, int to,
                                           SeatClass type, SeatInventoryView &output) const;
    [[nodiscard]] ServiceResult statisticsSnapshot(StatisticsSnapshot &out) const;
    [[nodiscard]] ServiceResult transferSnapshot(TransferSnapshot &snapshot) const;
    [[nodiscard]] ServiceResult searchTransfers(const TransferSearchQuery &query, TransferSearchResults &output,
                                                TransferSortMode mode = TransferSortMode::Arrival) const;
    [[nodiscard]] ServiceResult search(const TrainSearchQuery &query, TrainSortMode mode,
                                       QVector<TrainSearchResult> &output) const;

signals:
    void recordsChanged();
    void preferencesChanged();
    void plansChanged();
    void waitlistChanged();
    void releaseCommitted();

private:
    ApplicationController(std::unique_ptr<QTemporaryDir> directory, bool animationEnabled,bool analytics=false);
    ServiceResult seedStatistics();
    ServiceResult populateDecember(const QVector<Train> &templates);
    QTimer m_scheduler;
    ScanReport m_lastScan;
    bool m_startupPending = true;
    ServiceResult m_scheduleStatus{ServiceResult::Code::NotFound, "等待候补恢复"};
    [[nodiscard]] ServiceResult inventoryStatus() const;
    bool m_demo = false;
    bool m_practice = false;
    JsonDataStore m_store;
    StateDataStore m_stateStore;
    BookingState m_state;
    BookingService::Clock m_clock;
    RefundService::Listener m_listener;
    std::unique_ptr<QTemporaryDir> m_demoDirectory;
    SystemSettings m_settings;
    ServiceResult m_trainStatus{ServiceResult::Code::NotFound, "尚未加载车次"};
    ServiceResult m_settingsStatus{ServiceResult::Code::NotFound, "尚未加载设置"};
};

} // namespace rail
