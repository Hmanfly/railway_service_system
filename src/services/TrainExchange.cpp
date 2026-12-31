// 导入只产生预览请求，导出仅含 v1 静态定义。禁止通过导出绕过维护提交。
#include "services/TrainAdminService.h"
#include "infrastructure/JsonDataStore.h"
#include "../infrastructure/JsonFile.h"
#include <QJsonDocument>
#include <QSet>

namespace rail {
using Code=ServiceResult::Code;
ServiceResult TrainAdminService::readImport(const QString &path,AdminRequest &request) const
{
    QVector<Train> runs;
    if (auto status=JsonDataStore::readPlans(path,runs); !status.ok()) return status;
    if (runs.isEmpty()) return {Code::InvalidQuery,"文件没有可合并的计划"};
    request={AdminAction::Import,{},runs};
    return {Code::Success,{}};
}

ServiceResult TrainAdminService::exportRuns(const QString &path,const QStringList &ids) const
{
    const QFileInfo file(path);
    const auto parent=file.absoluteDir().canonicalPath();
    const auto base=m_store.m_directory.canonicalPath();
    if (file.suffix().compare("json",Qt::CaseInsensitive) || file.isSymLink() || parent.isEmpty()
        || (!base.isEmpty() && (parent==base || parent.startsWith(base+"/")))
        || (file.exists() && file.fileName().toLower()=="trains.json")
        || QStringList{"state.json","settings.json","demo-orders.json"}.contains(file.fileName().toLower()))
        return {Code::WriteError,"请在数据目录外选择独立的 .json 文件，不能覆盖业务文件"};
    if (auto status=m_store.checkCurrent(m_live); !status.ok()) return status;
    QVector<Train> plans;
    QByteArray digest;
    if (auto status=JsonDataStore(base).loadTrains(plans,digest); !status.ok()) return status;
    if (digest!=m_live.trainDigest) return {Code::StaleState,"运行计划已更改，请重新加载"};
    QSet<QString> selected(ids.begin(),ids.end());
    QVector<Train> result;
    for (const auto &t:plans) if (selected.remove(t.runID)) result.append(t);
    if (result.isEmpty() || !selected.isEmpty()) return {Code::InvalidQuery,"请选择有效的运行实例"};
    QSaveFile output(path);
    return json::commit(output,QJsonDocument(JsonDataStore::encodePlans(result)).toJson());
}
}
