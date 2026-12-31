// 调用者持有同一目录写锁。已有行按日志编号去重，不能因投影失败回滚已提交事务。
#include "JournalMirror.h"
#include "JsonFile.h"
#include "services/OperationLogService.h"
#include <QJsonDocument>
#include <QSet>
namespace rail {
namespace {
QString path(const QDir &dir){return dir.filePath("operation_logs.jsonl");}
}
bool hasTicketEvidence(const QDir &dir)
{
    QFile file(path(dir));
    if (QFileInfo(file).isSymLink()) return true;
    if (!file.exists()) return false;
    if (!file.open(QIODevice::ReadOnly)) return true;
    while (!file.atEnd()) {
        auto row=QJsonDocument::fromJson(file.readLine()).object();
        if (row.isEmpty() || row.contains("logID")) return true;
    }
    return file.error()!=QFileDevice::NoError;
}
ServiceResult appendProjection(const QDir &dir,const TicketJournal &journal,const QJsonArray &maintenance) noexcept
{
    using Code=ServiceResult::Code;
    const ServiceResult error{Code::WriteError,"日志副本异常，请检查 operation_logs.jsonl，已提交业务不受影响"};
    try {
        QFile file(path(dir));
        if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadWrite|QIODevice::Append)) return error;
        if (!file.seek(0)) return error;
        QSet<QString> seen;
        while (!file.atEnd()) {
            auto line=file.readLine();
            auto row=QJsonDocument::fromJson(line).object();
            auto key=row.value("logID").toString(row.value("id").toString());
            if (key.isEmpty() || !line.endsWith('\n')) return error;
            seen.insert(key);
        }
        if (file.error()!=QFileDevice::NoError) return error;
        auto append=[&](const QString &id,const QJsonObject &object){
            if (seen.contains(id)) return true;
            auto line=QJsonDocument(object).toJson(QJsonDocument::Compact)+'\n';
            return file.write(line)==line.size();
        };
        for (const auto &r:journal.logs)
            if (!append(r.logID,{{"logID",r.logID},{"operationType",OperationLogService::code(r.operationType)},
                {"operationTime",json::encodeTime(r.operationTime)},{"orderID",r.orderID},{"waitOrderID",r.waitOrderID},
                {"description",r.description},{"result",r.success},{"revision",r.revision}})) return error;
        for (auto entry:maintenance) {
            auto record=entry.toObject();
            record["result"]=true;
            if (!append(record.value("id").toString(),record)) return error;
        }
        if (!file.flush()) return error;
        return {Code::Success,"日志追加副本已同步"};
    } catch (...) {return error;}
}
}
