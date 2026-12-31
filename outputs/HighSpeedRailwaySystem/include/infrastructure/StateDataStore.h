// 动态文件同存订单、候补、事件和日志。磁盘记录与可发布管理器分开，派生库存永不单独落盘。
#pragma once

#include "managers/OrderManager.h"
#include "managers/WaitlistManager.h"
#include "models/OperationLogRecord.h"
#include "managers/TrainManager.h"
#include <QDir>
#include <QSaveFile>
#include <functional>
#include <memory>

namespace rail {

struct StateData {
    qint64 revision = 0;
    qint64 nextOrderSequence = 1;
    QDateTime updatedAt;
    QVector<Order> orders;
    WaitlistManager waitlist;
    TicketJournal journal;
};

// 车次、订单、候补链与事务日志的生命周期绑定。交换时不分配节点、不调用外部回调，保留管理器对象地址。
struct BookingState {
    TrainManager trains;
    OrderManager orders;
    WaitlistManager waitlist;
    TicketJournal journal;
    qint64 revision = 0;
    qint64 nextOrderSequence = 1;
    QByteArray digest;
    QByteArray trainDigest;

    // 为预览和真实写入复制完整候选，包含未处理事件和全部既有日志。
    [[nodiscard]] ServiceResult nextState(StateData &data) const;
    void swap(BookingState &other) noexcept;
};

class StateDataStore final {
public:
    // 仅替换最终临时文件的构造方式，测试可注入短写。提交协议始终使用 QSaveFile。
    using FileFactory = std::function<std::unique_ptr<QSaveFile>(const QString &)>;
    explicit StateDataStore(const QString &directory, bool demo = false, FileFactory factory = {});

    [[nodiscard]] QString lockPath() const { return m_directory.filePath("state.json.lock"); }
    [[nodiscard]] bool isDemo() const { return m_demo; }
    [[nodiscard]] ServiceResult checkCurrent(const BookingState &live) const;

    // 在临时管理器中校验全部记录并重建占用。失败不修改输出。
    [[nodiscard]] static ServiceResult prepare(const QVector<Train> &definitions,
                                               const StateData &data, BookingState &output);
private:
    friend class BookingTransactionService;
    friend class TrainAdminService;
    friend class BackupService;
    // 仅供持有同目录写锁的事务服务调用。损坏主文件不会自动被早一版的备份覆盖。
    ServiceResult load(const QVector<Train> &definitions, BookingState &output, QByteArray &original,
                       bool allowRecovery) const;
    ServiceResult save(const StateData &data, const QByteArray &original, BookingState &prepared) const;
    ServiceResult read(const QString &path, const QVector<Train> &definitions,
                       BookingState &output, QByteArray &bytes) const;

    QDir m_directory;
    bool m_demo;
    FileFactory m_factory;
};

} // namespace rail
