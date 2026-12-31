// 目录内使用同一写锁。先生成同级临时目录，三份字节和清单均写好后一次重命名。
#include "infrastructure/BackupService.h"
#include "infrastructure/JsonDataStore.h"
#include "services/TrainAdminTypes.h"
#include "JsonFile.h"
#include "JournalMirror.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <QLockFile>
#include <QTemporaryDir>
#include <QUuid>

namespace rail {
namespace {
using Code=ServiceResult::Code;
const QString plans="trains.json",tickets="state.json",preferences="settings.json";
const QStringList files={plans,tickets,preferences};
using Contents=QMap<QString,QByteArray>;
QByteArray sha(const QByteArray &s){return QCryptographicHash::hash(s,QCryptographicHash::Sha256).toHex();}
ServiceResult collect(const QDir &dir,Contents &out)
{
    for (const auto &name:files) {
        QFile f(dir.filePath(name));
        QFileInfo info(f);
        if (info.isSymLink() || (info.exists() && !info.isFile())) return {Code::ReadError,name+" 不是普通文件"};
        if (!info.exists()) continue;
        if (!f.open(QIODevice::ReadOnly)) return {Code::ReadError,"无法读取 "+name};
        out[name]=f.readAll();
        if (f.error()!=QFileDevice::NoError) return {Code::ReadError,"读取不完整 "+name};
    }
    return {Code::Success,{}};
}
QByteArray manifest(const Contents &data)
{
    QJsonObject checks;
    for (const auto &key:files) if (data.contains(key)) checks[key]=QString::fromLatin1(sha(data.value(key)));
    return QJsonDocument(QJsonObject{{"schemaVersion",1},{"sha256",checks}}).toJson();
}
QString stamp(){return QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz");}
ServiceResult protect(const QDir &dir,const Contents &data,QString &name,bool valid)
{
    auto root=dir.filePath("backup");
    if (QFileInfo(root).isSymLink() || !dir.mkpath("backup")) return {Code::WriteError,"请检查备份目录"};
    QTemporaryDir temp(root+"/.pending-XXXXXX");
    if (!temp.isValid()) return {Code::WriteError,"无法建立备份目录"};
    auto all=data;
    all["manifest.json"]=manifest(data);
    for (auto it=all.cbegin();it!=all.cend();++it) {
        QSaveFile file(temp.filePath(it.key()));
        if (auto s=json::commit(file,it.value()); !s.ok()) return s;
    }
    name=(valid?"snapshot-":"protected-")+stamp()+"-"+QUuid::createUuid().toString(QUuid::Id128).left(8);
    if (!QDir().rename(temp.path(),root+"/"+name)) return {Code::WriteError,"无法发布备份"};
    temp.setAutoRemove(false);
    return {Code::Success,"已备份至 "+name};
}
}
struct BackupService::Snapshot {
    Contents bytes;
    BookingState state;
    SystemSettings settings;
};
BackupService::BackupService(BookingState &state,const StateDataStore &store,Publish publish)
    :m_state(state),m_store(store),m_publish(std::move(publish)) {}
QStringList BackupService::archives() const
{
    QDir base(m_store.m_directory.filePath("backup"));
    if (QFileInfo(base.path()).isSymLink()) return {};
    return base.entryList({"snapshot-*"},QDir::Dirs|QDir::NoSymLinks,QDir::Name|QDir::Reversed);
}
QString BackupService::status() const
{
    auto dir=m_store.m_directory;
    QStringList lines{dir.absolutePath()};
    for (const auto &key:files) {
        QFileInfo info(dir.filePath(key));
        QFileInfo previous(dir.filePath("backup/"+key));
        lines<<key+"    "+(info.exists()?QString("%1 B    %2").arg(info.size()).arg(info.lastModified().toString(Qt::ISODate)):"未找到")
            +"    上一版  "+(previous.exists()?previous.lastModified().toString(Qt::ISODate):"无");
    }
    return lines.join("\n");
}
// 在快照自身目录运行同一版本解码和库存恢复，禁止回退读取其他目录里的文件。
ServiceResult BackupService::check(const QDir &dir,Snapshot &snap,bool archive) const
{
    if (auto s=collect(dir,snap.bytes); !s.ok()) return s;
    if (archive) {
        QFile f(dir.filePath("manifest.json"));
        if (QFileInfo(f).isSymLink() || !f.open(QIODevice::ReadOnly) || f.readAll()!=manifest(snap.bytes))
            return {Code::InvalidData,"归档文件缺失或 SHA-256 校验失败"};
    }
    JsonDataStore store(dir.path());
    QVector<Train> definitions;
    QByteArray digest,original;
    if (auto s=store.loadTrains(definitions,digest); !s.ok()) return s;
    if (auto s=store.loadSettings(snap.settings); !s.ok()) return s;
    StateDataStore state(dir.path(),m_store.isDemo());
    if (auto s=state.load(definitions,snap.state,original,false); !s.ok()) return s;
    snap.state.trainDigest=digest;
    const auto refs=trainReferences(snap.state);
    QSet<QString> ids;
    for (const auto &t:definitions) ids.insert(t.runID);
    for (auto it=refs.cbegin();it!=refs.cend();++it)
        if (!ids.contains(it.key())) return {Code::InvalidData,"备份中的业务引用缺少车次 "+it.key()};
    return {Code::Success,{}};
}
ServiceResult BackupService::create(QString &name)
{
    QLockFile lock(m_store.lockPath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) return {Code::Locked,"目录正在使用"};
    Snapshot now;
    if (auto s=check(m_store.m_directory,now,false); !s.ok()) return s;
    if (now.state.digest!=m_state.digest || now.state.trainDigest!=m_state.trainDigest)
        return {Code::StaleState,"请先重新加载正式文件"};
    return protect(m_store.m_directory,now.bytes,name,true);
}
ServiceResult BackupService::verify(const QString &name,const QString &file,RestorePreview &preview)
{
    preview={};
    SystemSettings settings;
    return execute(name,file,preview,nullptr,settings);
}
ServiceResult BackupService::restore(const QString &name,const QString &file,const RestorePreview &confirmed)
{
    RestorePreview checked;
    SystemSettings settings;
    auto s=execute(name,file,checked,&confirmed.token,settings);
    if (s.ok()) m_publish(settings,file==preferences);
    return s;
}
ServiceResult BackupService::execute(const QString &name,const QString &file,RestorePreview &p,
                                     const QByteArray *confirmed,SystemSettings &settings)
{
    QLockFile lock(m_store.lockPath());
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) return {Code::Locked,"目录正在使用"};
    const auto &dir=m_store.m_directory;
    if (!archives().contains(name) || !files.contains(file)) return {Code::InvalidQuery,"请选择归档和恢复目标"};
    Snapshot saved;
    if (auto s=check(QDir(dir.filePath("backup/"+name)),saved,true); !s.ok()) return s;
    if (!saved.bytes.contains(file)) return {Code::NotFound,"该归档未包含 "+file+"，不会以空数据代替"};
    Contents current;
    if (auto s=collect(dir,current); !s.ok()) return s;
    const auto other=file==tickets?plans:tickets;
    if (file!=preferences && (saved.bytes.value(other)!=current.value(other) || saved.bytes.contains(other)!=current.contains(other)))
        return {Code::InUse,"关联文件 "+other+" 已改变，不能混合不同快照"};
    if (file==plans && !current.contains(tickets) && (hasTicketEvidence(dir)||dir.exists("backup/state.json")))
        return {Code::InventoryUnavailable,"缺少订单主文件，请先修复订单数据"};
    const auto &data=saved.bytes[file];
    auto version=QJsonDocument::fromJson(data).object()["schemaVersion"].toInt();
    p.summary=QString("归档 v1    %1 UTC\n仅恢复 %2（v%3）。票务修订 %4 → %5，订单 %6 → %7，车次 %8 → %9。"
                      "\n恢复前自动保护当前文件。恢复票务会丢失快照之后的订单、改签及候补变化。")
        .arg(name,file).arg(version).arg(m_state.revision).arg(file==tickets?saved.state.revision:m_state.revision)
        .arg(m_state.orders.getOrderCount()).arg(file==tickets?saved.state.orders.getOrderCount():m_state.orders.getOrderCount())
        .arg(m_state.trains.getTrainCount()).arg(file==plans?saved.state.trains.getTrainCount():m_state.trains.getTrainCount());
    p.token=sha(name.toUtf8()+file.toUtf8()+manifest(current)+manifest(saved.bytes)+m_state.digest+m_state.trainDigest);
    if (!confirmed) return {Code::Success,p.summary};
    if (p.token!=*confirmed) return {Code::StaleState,"校验后数据发生变化，请重新校验"};
    Snapshot live;
    QString copy;
    if (auto guard=protect(dir,current,copy,check(dir,live,false).ok()); !guard.ok()) return guard;
    settings=saved.settings;
    QSaveFile output(dir.filePath(file));
    if (auto s=json::commit(output,data); !s.ok()) return s;
    if (file!=preferences) m_state.swap(saved.state);
    QJsonArray actions;
    actions.append(QJsonObject{{"id",QUuid::createUuid().toString(QUuid::Id128)},{"time",stamp()},
        {"action","恢复 "+file},{"source",name},{"revision",m_state.revision}});
    auto projected=appendProjection(dir,m_state.journal,actions);
    return {Code::Success,"已恢复 "+file+"，原文件保护于 "+copy+(projected.ok()?QString():"。"+projected.message)};
}
}
