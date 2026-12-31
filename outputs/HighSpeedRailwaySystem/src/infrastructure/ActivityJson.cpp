// 只保存候补业务值和历史事件，不保存活动队列节点、座位占用数组或试分配。
#include "ActivityJson.h"
#include "JsonFile.h"
#include "services/OperationLogService.h"
#include <QJsonArray>

namespace rail::json {
namespace {
using Code = ServiceResult::Code;
const QStringList statuses{"WAITING", "FULFILLED", "CANCELLED", "EXPIRED", "FAILED"};
const QStringList classes{"second", "first", "business"};
const QStringList positions{"window", "aisle", "middle"};

bool readList(const QJsonValue &value, QStringList &list)
{
    if (!value.isArray()) return false;
    for (const auto &entry : value.toArray()) {
        if (!entry.isString()) return false;
        list.append(entry.toString());
    }
    return true;
}

QJsonObject encodeWait(const WaitOrder &w)
{
    QJsonArray legs;
    for (qsizetype i = 0; i < w.requestedLegs.size(); ++i) {
        const auto &edge = w.requestedLegs.at(i);
        const auto &p = w.preferenceAt(i);
        legs.append(QJsonObject{{"runID", edge.trainRunID}, {"trainNumber", w.trainNumbers.at(i)}, {"fromIndex", edge.fromIndex}, {"toIndex", edge.toIndex},
            {"fromStation", edge.fromStation}, {"toStation", edge.toStation}, {"farePerTicket", edge.fare},
            {"departureTime", encodeTime(edge.departureTime)}, {"arrivalTime", encodeTime(edge.arrivalTime)},
            {"seatClass", classes.at(int(p.seatClass))}, {"allowFallback", p.allowFallback},
            {"seatPosition", p.seatPosition ? QJsonValue(positions.at(int(*p.seatPosition))) : QJsonValue()},
            {"preferredCarriage", p.preferredCarriage ? QJsonValue(*p.preferredCarriage) : QJsonValue()}});
    }
    return {{"waitOrderID", w.waitID}, {"sequenceNumber", w.sequenceNumber}, {"status", statuses.at(int(w.status))},
        {"phoneNumber", w.phoneNumber}, {"passengerNames", QJsonArray::fromStringList(w.passengerNames)},
        {"ticketCount", w.ticketCount}, {"expectedLegCount", w.expectedLegCount}, {"legs", legs},
        {"createTime", encodeTime(w.createTime)}, {"updatedAt", encodeTime(w.updatedAt)},
        {"lastAttemptAt", encodeTime(w.lastAttemptAt)}, {"attemptCount", w.attemptCount}, {"bypassCount", w.bypassCount},
        {"deadlineAt", encodeTime(w.deadline)}, {"maxWaitMinutes", w.maxWaitMinutes},
        {"departureCutoffMinutes", w.departureCutoffMinutes}, {"idempotencyKey", w.idempotencyKey},
        {"fulfilledOrderID", w.fulfilledOrderID}, {"lastFailureReason", w.lastFailureReason}};
}

bool readLeg(const QJsonObject &o, WaitOrder &w)
{
    if (!checkFields(o, {"runID","trainNumber","fromIndex","toIndex","fromStation","toStation","farePerTicket",
        "departureTime","arrivalTime","seatClass","seatPosition","preferredCarriage","allowFallback"}).isEmpty()
        || !o["allowFallback"].isBool()) return false;
    GraphEdge edge;
    edge.trainRunID = o["runID"].toString();
    edge.fromStation = o["fromStation"].toString();
    edge.toStation = o["toStation"].toString();
    edge.fromIndex = o["fromIndex"].toInt(-1);
    edge.toIndex = o["toIndex"].toInt(-1);
    edge.fare = o["farePerTicket"].toInteger(-1);
    if (!parseTime(o["departureTime"], edge.departureTime) || !parseTime(o["arrivalTime"], edge.arrivalTime))
        return false;
    SeatPreference p;
    p.seatClass = SeatClass(classes.indexOf(o["seatClass"].toString()));
    p.allowFallback = o["allowFallback"].toBool();
    if (!o["seatPosition"].isNull()) p.seatPosition = SeatPosition(positions.indexOf(o["seatPosition"].toString()));
    if (!o["preferredCarriage"].isNull()) p.preferredCarriage = o["preferredCarriage"].toInt(-1);
    w.appendLeg(edge, p);
    w.trainNumbers.append(o["trainNumber"].toString());
    return true;
}

bool readWait(const QJsonObject &o, WaitOrder &w)
{
    if (!checkFields(o, encodeWait(w).keys()).isEmpty() || !o["legs"].isArray()
        || !o["fulfilledOrderID"].isString() || !o["lastFailureReason"].isString()
        || !readList(o["passengerNames"], w.passengerNames)
        || !parseTime(o["createTime"], w.createTime) || !parseTime(o["updatedAt"], w.updatedAt)
        || !parseTime(o["deadlineAt"], w.deadline) || !parseTime(o["lastAttemptAt"], w.lastAttemptAt)) return false;
    w.waitID = o["waitOrderID"].toString();
    w.sequenceNumber = o["sequenceNumber"].toInteger(-1);
    w.status = WaitStatus(statuses.indexOf(o["status"].toString()));
    w.phoneNumber = o["phoneNumber"].toString();
    w.ticketCount = o["ticketCount"].toInt(-1);
    w.expectedLegCount = o["expectedLegCount"].toInt(-1);
    w.attemptCount = o["attemptCount"].toInteger(-1);
    w.bypassCount = o["bypassCount"].toInteger(-1);
    w.maxWaitMinutes = o["maxWaitMinutes"].toInt(-1);
    w.departureCutoffMinutes = o["departureCutoffMinutes"].toInt(-1);
    w.idempotencyKey = o["idempotencyKey"].toString();
    w.fulfilledOrderID = o["fulfilledOrderID"].toString();
    w.lastFailureReason = o["lastFailureReason"].toString();
    for (const auto &leg : o["legs"].toArray())
        if (!readLeg(leg.toObject(), w)) return false;
    return true;
}

QJsonObject encodeEvent(const InventoryChangeEvent &event)
{
    QJsonArray intervals;
    for (const auto &part : event.intervals)
        intervals.append(QJsonObject{{"runID", part.runID}, {"fromIndex", part.fromIndex}, {"toIndex", part.toIndex},
            {"seatClass", classes.at(int(part.seatClass))}, {"releasedSeatIDs", QJsonArray::fromStringList(part.seatIDs)}});
    return {{"eventID", event.eventID}, {"eventType", event.type==InventoryChangeEvent::Type::JourneyChange?"CHANGE_RELEASED":"SEATS_RELEASED"}, {"revision", event.revision},
            {"orderID", event.orderID}, {"createdAt", encodeTime(event.committedAt)}, {"intervals", intervals}};
}

bool readEvent(const QJsonObject &o, InventoryChangeEvent &event)
{
    if (!checkFields(o, encodeEvent(event).keys()).isEmpty() || !o["intervals"].isArray()
        || !parseTime(o["createdAt"], event.committedAt))
        return false;
    if (o["eventType"].toString()=="CHANGE_RELEASED") event.type=InventoryChangeEvent::Type::JourneyChange;
    else if (o["eventType"].toString()!="SEATS_RELEASED") return false;
    event.eventID = o["eventID"].toString();
    event.orderID = o["orderID"].toString();
    event.revision = o["revision"].toInteger(-1);
    for (const auto &v : o["intervals"].toArray()) {
        const auto p = v.toObject();
        ReleasedInterval part{};
        if (!checkFields(p, {"runID","fromIndex","toIndex","seatClass","releasedSeatIDs"}).isEmpty()
            || !readList(p["releasedSeatIDs"], part.seatIDs)) return false;
        part.runID = p["runID"].toString();
        part.fromIndex = p["fromIndex"].toInt(-1);
        part.toIndex = p["toIndex"].toInt(-1);
        part.seatClass = SeatClass(classes.indexOf(p["seatClass"].toString()));
        event.intervals.append(part);
    }
    return true;
}

bool readLog(const QJsonObject &o, OperationLogRecord &log)
{
    const auto type = OperationLogService::parse(o["operationType"].toString());
    if (!checkFields(o, {"logID","operationTime","operationType","orderID","waitOrderID","description",
                          "result","revision"}).isEmpty() || !type || !parseTime(o["operationTime"], log.operationTime)
        || !o["result"].isBool() || !o["orderID"].isString() || !o["waitOrderID"].isString()) return false;
    log.logID = o["logID"].toString();
    log.operationType = *type;
    log.orderID = o["orderID"].toString();
    log.waitOrderID = o["waitOrderID"].toString();
    log.description = o["description"].toString();
    log.success = o["result"].toBool();
    log.revision = o["revision"].toInteger(-1);
    return true;
}
} // namespace

ServiceResult decodeActivity(const QJsonObject &root, StateData &data)
{
    if (!root["waitOrders"].isArray() || !root["operationLogs"].isArray() || !root["pendingInventoryEvents"].isArray()
        || !readList(root["processedInventoryEventIDs"], data.journal.processed))
        return {Code::InvalidData, "候补、日志或库存事件数组无效"};
    QVector<WaitOrder> records;
    for (const auto &v : root["waitOrders"].toArray()) {
        WaitOrder w;
        if (!readWait(v.toObject(), w)) return {Code::InvalidData, "候补字段或行程格式错误"};
        records.append(w);
    }
    for (const auto &v : root["pendingInventoryEvents"].toArray()) {
        InventoryChangeEvent event;
        if (!readEvent(v.toObject(), event)) return {Code::InvalidData, "库存事件格式错误"};
        data.journal.pending.append(event);
    }
    for (const auto &v : root["operationLogs"].toArray()) {
        OperationLogRecord log;
        if (!readLog(v.toObject(), log)) return {Code::InvalidData, "操作日志格式错误"};
        data.journal.logs.append(log);
    }
    return data.waitlist.restore(records, root["nextWaitSequence"].toInteger(-1));
}

void encodeActivity(QJsonObject &root, const StateData &data)
{
    QJsonArray waits, events, logs;
    for (const auto &w : data.waitlist.getAllOrders()) waits.append(encodeWait(w));
    for (const auto &event : data.journal.pending) events.append(encodeEvent(event));
    for (const auto &log : data.journal.logs)
        logs.append(QJsonObject{{"logID", log.logID}, {"operationType", OperationLogService::code(log.operationType)},
            {"operationTime", encodeTime(log.operationTime)}, {"orderID", log.orderID}, {"waitOrderID", log.waitOrderID},
            {"description", log.description}, {"result", log.success}, {"revision", log.revision}});
    root["waitOrders"] = waits;
    root["nextWaitSequence"] = data.waitlist.getNextSequenceNumber();
    root["pendingInventoryEvents"] = events;
    root["processedInventoryEventIDs"] = QJsonArray::fromStringList(data.journal.processed);
    root["operationLogs"] = logs;
}
} // namespace rail::json
