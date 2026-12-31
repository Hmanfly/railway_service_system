// 计划变更只作用于定义副本。任何库存均来自空阵列初始化和后续正式订单重放。
#include "services/TrainAdminService.h"
#include "infrastructure/JsonDataStore.h"
#include "managers/SeatAllocator.h"
#include <QUuid>
#include <QSet>
namespace rail {
using Code=ServiceResult::Code;
TrainAdminService::TrainAdminService(BookingState &state,const StateDataStore &store,std::function<QDateTime()> clock,
                                     Publish published,StateDataStore::FileFactory factory)
    :m_live(state),m_store(store),m_clock(std::move(clock)),m_published(std::move(published)),m_factory(std::move(factory)) {}

QVector<Train> TrainAdminService::list(const AdminFilter &filter) const
{
    QVector<Train> result;
    for (const auto &run:m_live.trains.getAllTrains()) if (filter.matches(run)) result.append(run);
    return result;
}

ServiceResult TrainAdminService::copyPlan(const Train &source,QDate date,Train &result)
{
    if (!date.isValid()) return {Code::InvalidData,"请选择有效运行日期"};
    Train copy=source;
    copy.runID="RUN-"+QUuid::createUuid().toString(QUuid::Id128);
    // 每个时刻移动相同日数，保留跨午夜及后续多日停站，不能强行统一到首日。
    auto days=source.serviceDate.daysTo(date);
    copy.serviceDate=date;
    for (auto &s:copy.stations) {
        if (s.arrivalTime.isValid()) s.arrivalTime=s.arrivalTime.addDays(days);
        if (s.departureTime.isValid()) s.departureTime=s.departureTime.addDays(days);
    }
    for (auto &seat:copy.seats) seat.occupiedByOrderID.clear();
    if (auto check=JsonDataStore::validateTrainData({copy}); !check.ok()) return check;
    if (auto check=SeatAllocator::initializeInventory(copy); !check.ok()) return check;
    result=std::move(copy);
    return {Code::Success,{}};
}

// 显式使用与 SeatSelection 相同的过道分块。座号仅用于标识，邻接取车厢、排与列。
ServiceResult TrainAdminService::addCarriage(Train &train,int carriage,int rows,SeatClass type)
{
    if (carriage<1 || rows<1 || rows>200 || type<SeatClass::Second || type>SeatClass::Business)
        return {Code::InvalidData,"车厢编号须为正，批量生成支持 1 至 200 排及已知席别"};
    for (const auto &seat:train.seats)
        if (seat.carriageNumber==carriage) return {Code::DuplicateID,"车厢号已存在，请更换编号"};
    const QString layout=type==SeatClass::Second?"ABCDF":type==SeatClass::First?"ACDF":"ACF";
    for (int row=1;row<=rows;++row) for (auto label:layout) {
        auto position=label=='A' || label=='F'?SeatPosition::Window:label=='B'?SeatPosition::Middle:SeatPosition::Aisle;
        auto id=QString("%1-%2%3").arg(carriage,2,10,QChar('0')).arg(row,2,10,QChar('0')).arg(label);
        train.seats.append({id,carriage,row,QString(label),type,position,{}});
    }
    return {Code::Success,{}};
}

ServiceResult TrainAdminService::candidate(const BookingState &disk,const AdminRequest &request,AdminPreview &p)
{
    p={};
    p.before=disk.trains.getAllTrains();
    p.after=p.before;
    QHash<QString,int> positions;
    for (int i=0;i<p.before.size();++i) positions.insert(p.before.at(i).runID,i);
    const auto action=request.action;
    const bool replace=action==AdminAction::Edit || action==AdminAction::Remove;
    if (action<AdminAction::Create || action>AdminAction::Import)
        return {Code::InvalidQuery,"未知维护方式"};
    if ((replace || action==AdminAction::Copy) && !positions.contains(request.source))
        return {Code::NotFound,"原运行实例已不存在，请刷新"};
    const auto refs=trainReferences(disk);
    if (replace) {
        p.references=refs.value(request.source);
        if (!p.references.canEdit()) return {Code::InUse,p.references.reason()};
    }
    if (action==AdminAction::Remove) {
        if (!request.definitions.isEmpty()) return {Code::InvalidQuery,"删除不能包含新定义"};
        p.after.removeAt(positions.value(request.source));
        p.affected<<request.source;
    } else {
        if (request.definitions.isEmpty() || (action!=AdminAction::Import && request.definitions.size()!=1))
            return {Code::InvalidQuery,"请提供要维护的运行计划"};
        if (auto valid=JsonDataStore::validateTrainData(request.definitions); !valid.ok()) return valid;
        for (Train t:request.definitions) {
            if (t.seats.isEmpty()) return {Code::InvalidData,"请先定义物理座位"};
            if (replace && t.runID!=request.source) return {Code::InvalidID,"运行实例编号不可改写，请使用复制"};
            if (!replace && positions.contains(t.runID)) {
                if (action==AdminAction::Import && request.skipConflicts) { p.skipped<<t.runID; continue; }
                return {Code::DuplicateID,"运行实例已存在："+t.runID+"。"+refs.value(t.runID).reason()};
            }
            if (!replace && !refs.value(t.runID).canEdit()) return {Code::InUse,"编号仍被历史记录引用"};
            for (auto &s:t.seats) s.occupiedByOrderID.clear();
            if (auto check=SeatAllocator::initializeInventory(t); !check.ok()) return check;
            if (replace) p.after[positions.value(t.runID)]=t;
            else p.after.append(t);
            p.affected<<t.runID;
        }
    }
    if (p.affected.isEmpty()) return {Code::InvalidData,"所有实例均冲突，没有可合并的计划"};
    if (auto check=JsonDataStore::validateTrainData(p.after); !check.ok()) return check;
    p.checks={"运行实例","站点时序","区间票价","座位定义","业务引用"};
    return {Code::Success,{}};
}
}
