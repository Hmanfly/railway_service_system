// 读取和保存订单快照。主文件与备份使用同样的语义检查，绝不以空集合掩盖文件错误。
#include "JournalMirror.h"
#include "infrastructure/StateDataStore.h"
#include "services/InventoryRecoveryService.h"
#include "StateJson.h"
#include "ActivityJson.h"
#include "JsonFile.h"
#include <QCryptographicHash>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSet>
#include <type_traits>
#include <limits>
#include <utility>

namespace rail {
namespace {
using Code = ServiceResult::Code;

QByteArray fingerprint(const QByteArray &bytes)
{
    return QCryptographicHash::hash(bytes, QCryptographicHash::Sha256);
}

bool storable(const QDateTime &time)
{
    QDateTime check;
    return time.isValid() && json::parseTime(json::encodeTime(time), check)
        && check == time && check.offsetFromUtc() == time.offsetFromUtc();
}
} // namespace

ServiceResult BookingState::nextState(StateData &data) const
{
    if (revision == std::numeric_limits<qint64>::max())
        return {Code::InvalidData, "版本已达上限"};
    data.revision = revision + 1;
    data.nextOrderSequence = nextOrderSequence;
    data.orders = orders.getAllOrders();
    data.journal = journal;
    return data.waitlist.restore(waitlist.getAllOrders(), waitlist.getNextSequenceNumber());
}

void BookingState::swap(BookingState &other) noexcept
{
    static_assert(std::is_nothrow_swappable_v<TrainManager> && std::is_nothrow_swappable_v<OrderManager>);
    static_assert(std::is_nothrow_swappable_v<WaitlistManager>);
    std::swap(waitlist, other.waitlist);
    journal.pending.swap(other.journal.pending);
    journal.processed.swap(other.journal.processed);
    journal.logs.swap(other.journal.logs);
    std::swap(trains, other.trains);
    std::swap(orders, other.orders);
    std::swap(revision, other.revision);
    std::swap(nextOrderSequence, other.nextOrderSequence);
    digest.swap(other.digest);
    trainDigest.swap(other.trainDigest);
}

StateDataStore::StateDataStore(const QString &directory, bool demo, FileFactory factory)
    : m_directory(QDir(directory).absolutePath()), m_demo(demo), m_factory(std::move(factory)) {}

// 版本 0 仅表示内存中的首次运行。每张历史订单也保留车次引用以支持详情查询。
ServiceResult StateDataStore::prepare(const QVector<Train> &definitions, const StateData &data,
                                      BookingState &output)
{
    if (data.revision < 0 || data.nextOrderSequence <= data.orders.size()
        || (data.revision == 0 && (!data.orders.isEmpty() || data.nextOrderSequence != 1))
        || (data.revision > 0 && !storable(data.updatedAt)))
        return {Code::InvalidData, "状态版本、订单序号或更新时间不合法"};

    BookingState candidate;
    candidate.revision = data.revision;
    candidate.nextOrderSequence = data.nextOrderSequence;
    QSet<QString> referenced;
    for (const auto &order : data.orders) {
        if (order.status == OrderStatus::REFUNDED && !order.refund && !order.legacyRefund)
            return {Code::InvalidData, "退票订单缺少凭证"};
        if (order.refund && !storable(order.refund->refundTime))
            return {Code::InvalidData, "无法保存退票时间"};
        if (!storable(order.createTime) || !storable(order.updatedAt) || order.updatedAt > data.updatedAt)
            return {Code::InvalidData, "订单时刻无效或晚于文件更新时间"};
        if (auto added = candidate.orders.addOrder(order); !added.ok())
            return added;
        // 管理器自身的移除保护也保留全部已成交行程，不能只检查改签后的末版。
        for (const auto &record:order.changeHistory) {
            for (const auto &leg:record.previousLegs) referenced.insert(leg.runID);
            for (const auto &leg:record.newLegs) referenced.insert(leg.runID);
        }
        for (const auto &leg : order.legs)
            referenced.insert(leg.runID);
    }
    const auto waits = data.waitlist.getAllOrders();
    if (auto result = candidate.waitlist.restore(waits, data.waitlist.getNextSequenceNumber()); !result.ok())
        return result;
    candidate.journal = data.journal;
    for (const auto &wait : waits) {
        for (const auto &leg : wait.requestedLegs)
            referenced.insert(leg.trainRunID);
    }
    for (const auto &event:data.journal.pending)
        for (const auto &interval:event.intervals) referenced.insert(interval.runID);
    candidate.trains = TrainManager([referenced](const QString &id) { return referenced.contains(id); });
    for (const auto &train : definitions) {
        if (auto added = candidate.trains.addTrain(train); !added.ok())
            return added;
    }
    auto status = InventoryRecoveryService::recover(candidate.trains, data.orders);
    if (status.ok()) status = json::validateActivity(data);
    if (status.ok()) output.swap(candidate);
    return status;
}

ServiceResult StateDataStore::read(const QString &path, const QVector<Train> &definitions,
                                    BookingState &output, QByteArray &bytes) const
{
    QJsonObject root;
    if (auto result = json::readObject(path, root, &bytes, json::stateVersion); !result.ok())
        return result;
    StateData data;
    if (auto result = json::decodeState(root, m_demo, data); !result.ok())
        return result;
    if (auto result = prepare(definitions, data, output); !result.ok())
        return {Code::InvalidData, result.message}; // 引用缺失不能误判为文件不存在。
    output.digest = fingerprint(bytes);
    if (root.value("schemaVersion").toInt() < 4)
        return {Code::Success, QString("已读取 v%1 订单，下次交易将先备份再升级至 v4").arg(root["schemaVersion"].toInt())};
    return {Code::Success, {}};
}

ServiceResult StateDataStore::load(const QVector<Train> &definitions, BookingState &output,
                                    QByteArray &original, bool allowRecovery) const
{
    const auto path = m_directory.filePath("state.json");
    if (!m_demo && m_directory.exists("demo-orders.json"))
        return {Code::InventoryUnavailable, "课程样例只能通过独立演示入口载入"};
    const auto main = read(path, definitions, output, original);
    if (main.ok())
        return main;
    if (QFileInfo(m_directory.filePath("backup")).isSymLink())
        return {Code::ReadError, "备份目录不能为符号链接"};
    BookingState recovered;
    QByteArray backup;
    const auto check = read(m_directory.filePath("backup/state.json"), definitions, recovered, backup);
    if (main.code != Code::NotFound) {
        const auto advice = check.ok() ? "。上一份备份通过校验，请核对后手动恢复"
                                       : "。未找到可恢复的有效备份";
        return {main.code, main.message + advice};
    }
    if (check.code == Code::NotFound && hasTicketEvidence(m_directory))
        return {Code::InventoryUnavailable,"检测到票务日志但状态文件缺失，请恢复备份"};
    if (check.code == Code::NotFound)
        return prepare(definitions, {}, output);
    if (!check.ok())
        return {check.code, "主文件缺失且备份无效，" + check.message};
    if (!allowRecovery)
        return {Code::StaleState, "主文件已移除，已保留原有库存，请核对备份并重启"};
    // 只在冷启动且主文件确实不存在时恢复。备份自身始终保留。
    QSaveFile file(path);
    if (auto written = json::commit(file, backup); !written.ok())
        return written;
    original = backup;
    output.swap(recovered);
    return {Code::Success, QString("主文件缺失，已从备份恢复版本 %1（格式 v%2），请核对最近订单")
        .arg(output.revision).arg(QJsonDocument::fromJson(backup).object().value("schemaVersion").toInt())};
}

ServiceResult StateDataStore::checkCurrent(const BookingState &live) const
{
    // 维护不改变票务修订号，故只检查 state.json 无法识别跨进程时刻表变化。
    if (!live.trainDigest.isEmpty()) {
        QFile plans(m_directory.filePath("trains.json"));
        if (QFileInfo(plans).isSymLink() || !plans.open(QIODevice::ReadOnly) || fingerprint(plans.readAll())!=live.trainDigest)
            return {Code::StaleState,"车次定义已变化，请重新加载"};
    }
    // 即使另一实例手工替换了同 revision 的内容，旧窗口也不能继续展示或提交旧库存。
    const auto path = m_directory.filePath("state.json");
    if (live.revision == 0) {
        const QFileInfo main(path), backup(m_directory.filePath("backup/state.json"));
        if (!main.exists() && !main.isSymLink() && !backup.exists() && !backup.isSymLink())
            return {Code::Success, {}};
    } else {
        QJsonObject root;
        QByteArray bytes;
        const auto read = json::readObject(path, root, &bytes, json::stateVersion);
        if (read.ok() && root.value("revision").toInteger(-1) == live.revision && fingerprint(bytes) == live.digest)
            return {Code::Success, {}};
    }
    return {Code::StaleState, "state.json 已变化或异常，请在系统信息中重新加载"};
}

// prepared 已经过全量库存恢复，original 为同一把锁下读取并验证的完整原文。
ServiceResult StateDataStore::save(const StateData &data, const QByteArray &original,
                                    BookingState &prepared) const
{
    const auto bytes = QJsonDocument(json::encodeState(data, m_demo)).toJson(QJsonDocument::Indented);
    prepared.digest = fingerprint(bytes);
    const auto path = m_directory.filePath("state.json");
    if (!original.isEmpty()) {
        const auto backup = m_directory.filePath("backup/state.json");
        if (QFileInfo(m_directory.filePath("backup")).isSymLink() || QFileInfo(backup).isSymLink()
            || !m_directory.mkpath("backup"))
            return {Code::WriteError, "无法安全创建订单备份"};
        QSaveFile previous(backup);
        if (auto result = json::commit(previous, original); !result.ok())
            return result;
    }
    auto file = m_factory ? m_factory(path) : std::make_unique<QSaveFile>(path);
    if (!file || file->fileName() != path || QFileInfo(path).isSymLink())
        return {Code::WriteError, "订单文件目标无效"};
    return json::commit(*file, bytes);
}
} // namespace rail
