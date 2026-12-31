// 运行计划维护。预览与提交使用同一候选构造函数，提交时必须重新取得共享锁。
#pragma once
#include "services/TrainAdminTypes.h"
#include <QJsonArray>

namespace rail {
class TrainAdminService final {
public:
    using Publish=std::function<void()>;
    TrainAdminService(BookingState &state,const StateDataStore &store,std::function<QDateTime()> clock,
                      Publish published={},StateDataStore::FileFactory factory={});
    static ServiceResult copyPlan(const Train &source,QDate date,Train &result);
    static ServiceResult addCarriage(Train &train,int carriage,int rows,SeatClass type);
    // 根据已验证的文件快照检查引用，生成静态候选。此步骤不写盘、不发布库存。
    static ServiceResult candidate(const BookingState &disk,const AdminRequest &request,AdminPreview &result);
    ReferenceIndex references() const { return trainReferences(m_live); }
    QVector<Train> list(const AdminFilter &filter={}) const;
    // 预览持锁重放有效订单，确认令牌绑定两个文件和请求。提交不信任界面回传的候选数据。
    ServiceResult preview(const AdminRequest &request,AdminPreview &result) const;
    ServiceResult commit(const AdminRequest &request,const AdminPreview &shown);
    ServiceResult readImport(const QString &path,AdminRequest &request) const;
    ServiceResult exportRuns(const QString &path,const QStringList &ids) const;
    ServiceResult history(QJsonArray &logs) const;
private:
    ServiceResult transaction(const AdminRequest &,AdminPreview &,const QByteArray *confirmation) const;
    BookingState &m_live;
    const StateDataStore &m_store;
    std::function<QDateTime()> m_clock;
    Publish m_published;
    StateDataStore::FileFactory m_factory;
};
}
