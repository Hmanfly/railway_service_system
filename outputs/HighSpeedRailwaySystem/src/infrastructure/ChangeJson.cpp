// v4 每一段同时保存成交事实和站点时刻，不引用可能已撤销的旧车次。
#include "ChangeJson.h"
#include "JsonFile.h"
#include <QCryptographicHash>
#include <QJsonDocument>

namespace rail::json {
namespace {
QJsonArray encodeJourney(const QVector<OrderLeg> &legs,const QVector<LegSchedule> &schedule)
{
    QJsonArray rows;
    for (qsizetype i=0;i<legs.size();++i) {
        const auto &leg=legs.at(i);
        const auto &t=schedule.at(i);
        rows.append(QJsonObject{{"runID",leg.runID},{"fromIndex",leg.fromIndex},{"toIndex",leg.toIndex},
            {"seatClass",int(leg.seatClass)},{"seatIDs",QJsonArray::fromStringList(leg.seatIDs)},
            {"farePerTicket",leg.farePerTicket},{"trainNumber",t.trainNumber},{"fromStation",t.fromStation},
            {"toStation",t.toStation},{"departureTime",encodeTime(t.departureTime)},{"arrivalTime",encodeTime(t.arrivalTime)}});
    }
    return rows;
}

bool decodeJourney(const QJsonValue &value,QVector<OrderLeg> &legs,QVector<LegSchedule> &schedule)
{
    for (const auto &row:value.toArray()) {
        const auto o=row.toObject();
        OrderLeg leg;
        leg.runID=o["runID"].toString();
        leg.fromIndex=o["fromIndex"].toInt(-1);
        leg.toIndex=o["toIndex"].toInt(-1);
        leg.farePerTicket=o["farePerTicket"].toInteger(-1);
        leg.seatClass=SeatClass(o["seatClass"].toInt(-1));
        for (const auto &id:o["seatIDs"].toArray()) leg.seatIDs.append(id.toString());
        LegSchedule t{o["trainNumber"].toString(),o["fromStation"].toString(),o["toStation"].toString(),{},{}};
        if (!parseTime(o["departureTime"],t.departureTime) || !parseTime(o["arrivalTime"],t.arrivalTime)) return false;
        legs.append(leg);
        schedule.append(t);
    }
    return !legs.isEmpty();
}

QJsonObject encode(const ChangeRecord &c)
{
    QJsonObject o{{"orderID",c.orderID},{"changeID",c.changeID},{"changeTime",encodeTime(c.changeTime)},
        {"idempotencyKey",c.idempotencyKey},{"previousRevision",c.previousRevision},{"committedRevision",c.committedRevision},
        {"previousLegs",encodeJourney(c.previousLegs,c.previousSchedule)},{"newLegs",encodeJourney(c.newLegs,c.newSchedule)},
        {"previousAmount",c.previousAmount},{"newAmount",c.newAmount},{"priceDifference",c.priceDifference},
        {"settlementType",int(c.settlementType)},{"settlementStatus","SETTLED"},
        {"confirmation",QString::fromLatin1(c.confirmation.toHex())}};
    // 仅用于发现意外损坏。仍须独立校验每段金额、衔接和最终订单。
    auto hash=QCryptographicHash::hash(QJsonDocument(o).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256);
    o["checksum"]=QString::fromLatin1(hash.toHex());
    return o;
}
}
QJsonArray encodeHistory(const Order &order)
{
    QJsonArray result;
    for (const auto &c:order.changeHistory) result.append(encode(c));
    return result;
}

bool decodeHistory(const QJsonValue &value,Order &order)
{
    if (!value.isArray()) return false;
    for (const auto &item:value.toArray()) {
        const auto o=item.toObject();
        ChangeRecord c;
        c.changeID=o["changeID"].toString();
        c.orderID=o["orderID"].toString();
        c.idempotencyKey=o["idempotencyKey"].toString();
        c.previousRevision=o["previousRevision"].toInteger(-1);
        c.committedRevision=o["committedRevision"].toInteger(-1);
        c.previousAmount=o["previousAmount"].toInteger(-1);
        c.newAmount=o["newAmount"].toInteger(-1);
        c.priceDifference=o["priceDifference"].toInteger();
        c.settlementType=SettlementType(o["settlementType"].toInt(-1));
        c.settlementStatus=SettlementStatus::Settled;
        c.confirmation=QByteArray::fromHex(o["confirmation"].toString().toLatin1());
        // 规范编码回比同时拒绝类型错误、字段增删、非成功结算以及摘要不符。
        if (!parseTime(o["changeTime"],c.changeTime)
            || !decodeJourney(o["previousLegs"],c.previousLegs,c.previousSchedule)
            || !decodeJourney(o["newLegs"],c.newLegs,c.newSchedule) || encode(c)!=o) return false;
        order.changeHistory.append(c);
    }
    return true;
}
}
