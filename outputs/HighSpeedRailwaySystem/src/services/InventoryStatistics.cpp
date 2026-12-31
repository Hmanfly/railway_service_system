// 乘车日筛选运行实例，交易日期、来源和订单状态不裁剪物理库存。
#include "services/InventoryStatistics.h"
#include "managers/SeatAllocator.h"

namespace rail::stats {
namespace {
using Code=ServiceResult::Code;
ServiceResult inspect(const Train &t,const StatisticsQuery &q,TrainUse &row)
{
    if (t.stations.size()<2) return {Code::InvalidData,"列车缺少站间区间"};
    row.runID=t.runID;
    row.number=t.trainNumber;
    row.date=day(t.stations.first().departureTime);
    int end=int(t.stations.size()-1);
    for (int i=0;i<end;++i)
        row.intervals.append({t.stations.at(i).stationName,t.stations.at(i+1).stationName});
    for (auto type:{SeatClass::Second,SeatClass::First,SeatClass::Business}) {
        if (q.seatClass && *q.seatClass!=type) continue;
        SeatInventoryView view;
        auto status=SeatAllocator::inspect(t,0,end,type,view);
        if (!status.ok()) return status;
        // 由已有分配器检查同一座位连续空闲，不能拼接不同座位的空闲格。
        row.through+=view.availableSeatCount;
        row.seats+=view.rows.size();
        for (const auto &seat:view.rows) {
            for (int i=0;i<end;++i) {
                auto &segment=row.intervals[i];
                ++segment.capacity;
                segment.occupied+=seat.owners.at(i)!=0;
            }
        }
        if (!view.rows.isEmpty()) row.views.append(std::move(view));
    }
    for (const auto &part:row.intervals) {
        row.cells+=part.capacity;
        row.occupied+=part.occupied;
    }
    return {Code::Success,{}};
}
}

ServiceResult inventory(const StatisticsSnapshot &s,const StatisticsQuery &q,const PassengerStats &p,InventoryStats &out)
{
    InventoryStats result;
    Ranks runs,segments;
    QHash<QString,qint64> sold,active;
    for (const auto &r:p.trains) sold.insert(r.runID,r.value);
    for (const auto &r:p.activeTrains) active.insert(r.runID,r.value);
    for (const auto &t:s.runs) {
        if ((!q.runID.isEmpty() && q.runID!=t.runID) || (!q.trainNumber.isEmpty() && q.trainNumber!=t.trainNumber)) continue;
        if (t.stations.size()<2) return {Code::InvalidData,"车次定义不完整"};
        if (q.basis==DateBasis::Departure && !includes(q,day(t.stations.first().departureTime))) continue;
        TrainUse row;
        if (auto check=inspect(t,q,row); !check.ok()) return check;
        row.sold=sold.value(t.runID);
        row.active=active.value(t.runID);
        // 分子分母分别累加后再除，零容量项保留为不适用且不参与排名。
        if (!add(result.cells,row.cells).ok() || !add(result.occupied,row.occupied).ok())
            return {Code::InvalidData,"库存格数超出范围"};
        result.seats+=row.seats;
        result.through+=row.through;
        auto label=t.trainNumber+" · "+t.runID;
        runs.append({label,row.occupied,row.cells,t.runID});
        for (const auto &part:row.intervals)
            segments.append({label+"   "+part.from+" → "+part.to,part.occupied,part.capacity,t.runID});
        result.runs.append(std::move(row));
    }
    result.busiest=rank(runs,true);
    result.sections=rank(segments,true);
    out=std::move(result);
    return {Code::Success,{}};
}
}
