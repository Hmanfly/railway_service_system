// 与票务共用 state.json.lock。只提交 trains.json，成功记录和定义具有同一提交点。
#include "../infrastructure/JournalMirror.h"
#include "services/TrainAdminService.h"
#include "services/BookingTransactionService.h"
#include "../infrastructure/JsonFile.h"
#include <QCryptographicHash>
#include <QLockFile>
#include <QJsonDocument>
#include <QUuid>

namespace rail {
namespace {
using Code=ServiceResult::Code;
QByteArray hash(const QByteArray &bytes) { return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256); }

ServiceResult save(const QDir &dir,const QByteArray &previous,const QByteArray &bytes,
                   const StateDataStore::FileFactory &factory)
{
    const auto path=dir.filePath("trains.json");
    if (!previous.isEmpty()) {
        const auto target=dir.filePath("backup/trains.json");
        if (QFileInfo(dir.filePath("backup")).isSymLink() || QFileInfo(target).isSymLink() || !dir.mkpath("backup"))
            return {Code::WriteError,"无法备份计划，请检查 backup 目录"};
        QSaveFile backup(target);
        if (auto status=json::commit(backup,previous); !status.ok()) return status;
    }
    auto file=factory?factory(path):std::make_unique<QSaveFile>(path);
    if (!file || file->fileName()!=path || QFileInfo(path).isSymLink()) return {Code::WriteError,"维护目标文件无效"};
    return json::commit(*file,bytes);
}

QByteArray fingerprint(const AdminRequest &r,const QByteArray &schedule,const QByteArray &tickets)
{
    QByteArray bytes;
    QDataStream stream(&bytes,QIODevice::WriteOnly);
    stream<<schedule<<tickets<<int(r.action)<<r.source<<r.skipConflicts
          <<QJsonDocument(JsonDataStore::encodePlans(r.definitions)).toJson(QJsonDocument::Compact);
    return hash(bytes);
}
}

ServiceResult TrainAdminService::history(QJsonArray &logs) const
{
    QVector<Train> plans;
    return JsonDataStore::readPlans(m_store.m_directory.filePath("trains.json"),plans,nullptr,&logs);
}

ServiceResult TrainAdminService::preview(const AdminRequest &request,AdminPreview &result) const
{
    result={};
    return transaction(request,result,nullptr);
}

ServiceResult TrainAdminService::commit(const AdminRequest &request,const AdminPreview &shown)
{
    AdminPreview checked;
    auto status=transaction(request,checked,&shown.token);
    if (status.ok() && m_published) m_published(); // 锁已释放，允许界面重新取数。
    return status;
}

// 预览和提交均在锁内重读两份原文。确认令牌绑定文件摘要、请求类型、来源及所有静态字段。
ServiceResult TrainAdminService::transaction(const AdminRequest &r,AdminPreview &p,const QByteArray *confirmation) const
{
    const auto &dir=m_store.m_directory;
    if (!dir.mkpath(".")) return {Code::WriteError,"无法建立数据目录"};
    QLockFile lock(m_store.lockPath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) return {Code::Locked,"另一实例正在更新，请稍后重试"};
    QVector<Train> old;
    QByteArray bytes,tickets;
    QJsonArray journal;
    auto status=JsonDataStore::readPlans(dir.filePath("trains.json"),old,&bytes,&journal);
    if (!status.ok() && status.code!=Code::NotFound) return status;
    if (!status.ok() && (dir.exists("state.json") || dir.exists("backup/trains.json")))
        return {Code::InventoryUnavailable,"计划缺失，请检查数据目录并先恢复备份"};
    const auto digest=status.ok()?hash(bytes):QByteArray{};
    BookingState disk;
    if (auto read=m_store.load(old,disk,tickets,false); !read.ok()) return read;
    if (digest!=m_live.trainDigest || disk.revision!=m_live.revision || disk.digest!=m_live.digest
        || !BookingTransactionService::sameInventory(m_live.trains,disk.trains))
        return {Code::StaleState,"运行计划或票务状态已变化，请重新加载后再预览"};
    if (auto valid=candidate(disk,r,p); !valid.ok()) return valid;
    auto token=fingerprint(r,digest,disk.digest);
    if (confirmation && *confirmation!=token) return {Code::StaleState,"预览已失效，请核对新版本"};
    // 使用同一动态文件重建整份候选，重放所有订单、候补、日志和待处理事件，绝不清空现存占用。
    BookingState prepared;
    if (auto check=m_store.load(p.after,prepared,tickets,false); !check.ok()) return check;
    if (prepared.digest!=disk.digest) return {Code::StaleState,"订单已变化，请重新加载"};
    p.checks<<"库存恢复";
    p.token=token;
    if (!confirmation) return {Code::Success,{}};
    const auto time=m_clock();
    if (!time.isValid()) return {Code::InvalidData,"业务时钟无效"};
    const QStringList operations={"新建车次","编辑车次","复制计划","删除车次","合并导入"};
    journal.append(QJsonObject{{"schemaVersion",1},{"id",QUuid::createUuid().toString(QUuid::Id128)},
        {"time",json::encodeTime(time)},{"action",operations.at(int(r.action))},{"source",r.source},
        {"runs",QJsonArray::fromStringList(p.affected)},{"revision",disk.revision}});
    const auto encoded=QJsonDocument(JsonDataStore::encodePlans(p.after,journal)).toJson();
    prepared.trainDigest=hash(encoded);
    if (auto saved=save(dir,bytes,encoded,m_factory); !saved.ok()) return saved;
    m_live.swap(prepared);
    (void)appendProjection(m_store.m_directory,m_live.journal,journal);
    return {Code::Success,{}};
}
}
