// 严格映射版本 1 至 4 的字段、枚举与带时区时刻。金额直接用 Qt 6 的有符号 64 位整数。
#include "StateJson.h"
#include "ActivityJson.h"
#include "ChangeJson.h"
#include "JsonFile.h"
#include <QJsonArray>
#include <QMap>

namespace rail::json {
namespace {
using Code = ServiceResult::Code;
const QMap<QString, OrderStatus> statuses{{"ACTIVE", OrderStatus::ACTIVE},
    {"REFUNDED", OrderStatus::REFUNDED}, {"CANCELLED", OrderStatus::CANCELLED}};
const QMap<QString, SeatClass> classes{{"second", SeatClass::Second}, {"first", SeatClass::First},
                                      {"business", SeatClass::Business}};

bool strings(const QJsonValue &value, QStringList &out)
{
    if (!value.isArray())
        return false;
    for (const auto &entry : value.toArray()) {
        if (!entry.isString())
            return false;
        out.append(entry.toString());
    }
    return true;
}

QString decodeLeg(const QJsonObject &object, OrderLeg &leg)
{
    auto error = checkFields(object, {"runID", "fromIndex", "toIndex", "seatIDs", "seatClass", "farePerTicket"});
    if (!error.isEmpty())
        return error;
    leg.runID = object.value("runID").toString();
    leg.fromIndex = object.value("fromIndex").toInt(-1);
    leg.toIndex = object.value("toIndex").toInt(-1);
    leg.farePerTicket = object.value("farePerTicket").toInteger(-1);
    if (leg.runID.isEmpty() || leg.fromIndex < 0 || leg.toIndex <= leg.fromIndex || leg.farePerTicket <= 0)
        return "运行编号、区间索引或整数分票价无效";
    const auto type = classes.constFind(object.value("seatClass").toString());
    if (type == classes.cend() || !strings(object.value("seatIDs"), leg.seatIDs))
        return "席别或座位数组无效";
    leg.seatClass = type.value();
    return {};
}

// v1 没有退款信息。迁移时显式保存来源，绝不补造历史凭证。
QString decodeRefund(const QJsonValue &value, int version, Order &order)
{
    if (version == 1) {
        order.legacyRefund = order.status == OrderStatus::REFUNDED;
        return {};
    }
    if (value == QJsonValue("legacy-v1")) {
        order.legacyRefund = true;
        return {};
    }
    if (value.isNull())
        return order.status == OrderStatus::REFUNDED ? "已退票订单缺少凭证" : QString();
    const auto object = value.toObject();
    const auto error = checkFields(object, {"refundID", "orderID", "refundTime", "refundAmount",
                                             "refundedTicketCount", "idempotencyKey"});
    if (!error.isEmpty())
        return "refund." + error;
    RefundRecord record;
    record.refundID = object.value("refundID").toString();
    record.orderID = object.value("orderID").toString();
    record.refundAmount = object.value("refundAmount").toInteger(-1);
    record.refundedTicketCount = object.value("refundedTicketCount").toInt(-1);
    record.idempotencyKey = object.value("idempotencyKey").toString();
    if (!parseTime(object.value("refundTime"), record.refundTime))
        return "退票时间必须含时区";
    order.refund = record;
    return {};
}

QJsonValue encodeRefund(const Order &order)
{
    if (order.legacyRefund)
        return QStringLiteral("legacy-v1");
    if (!order.refund)
        return QJsonValue::Null;
    const auto &r = *order.refund;
    return QJsonObject{{"refundID", r.refundID}, {"orderID", r.orderID},
                       {"refundAmount", r.refundAmount}, {"refundTime", encodeTime(r.refundTime)},
                       {"refundedTicketCount", r.refundedTicketCount}, {"idempotencyKey", r.idempotencyKey}};
}

QString decodeOrder(const QJsonObject &object, int version, Order &order)
{
    QStringList fields{"orderID", "status", "phoneNumber", "createTime", "updatedAt",
        "ticketCount", "passengerNames", "expectedLegCount", "legs", "totalAmount", "idempotencyKey"};
    if (version >= 2)
        fields.append("refund");
    if (version>=4) {
        fields.append("changeHistory");
        if (!decodeHistory(object.value("changeHistory"),order)) return "改签历史缺失或损坏";
    }
    auto error = checkFields(object, fields);
    if (!error.isEmpty())
        return error;
    order.orderID = object.value("orderID").toString();
    order.phoneNumber = object.value("phoneNumber").toString();
    order.idempotencyKey = object.value("idempotencyKey").toString();
    order.ticketCount = object.value("ticketCount").toInt(-1);
    order.expectedLegCount = object.value("expectedLegCount").toInt(-1);
    order.totalAmount = object.value("totalAmount").toInteger(-1);
    const auto status = statuses.constFind(object.value("status").toString());
    if (status == statuses.cend())
        return "未知订单状态";
    order.status = status.value();
    if (!parseTime(object.value("createTime"), order.createTime)
        || !parseTime(object.value("updatedAt"), order.updatedAt))
        return "订单时间必须含时区";
    if (!strings(object.value("passengerNames"), order.passengerNames) || !object.value("legs").isArray())
        return "乘客名单或行程数组无效";
    for (const auto &value : object.value("legs").toArray()) {
        OrderLeg leg;
        error = decodeLeg(value.toObject(), leg);
        if (!error.isEmpty())
            return QString("legs[%1] ").arg(order.legs.size()) + error;
        order.legs.append(leg);
    }
    return decodeRefund(object.value("refund"), version, order);
}

QJsonObject encodeOrder(const Order &order)
{
    QJsonArray legs;
    for (const auto &leg : order.legs) {
        legs.append(QJsonObject{{"runID", leg.runID}, {"fromIndex", leg.fromIndex}, {"toIndex", leg.toIndex},
            {"seatIDs", QJsonArray::fromStringList(leg.seatIDs)}, {"seatClass", classes.key(leg.seatClass)},
            {"farePerTicket", leg.farePerTicket}});
    }
    return {{"orderID", order.orderID}, {"status", statuses.key(order.status)}, {"phoneNumber", order.phoneNumber},
            {"createTime", encodeTime(order.createTime)}, {"updatedAt", encodeTime(order.updatedAt)},
            {"ticketCount", order.ticketCount}, {"passengerNames", QJsonArray::fromStringList(order.passengerNames)},
            {"expectedLegCount", order.expectedLegCount}, {"legs", legs}, {"totalAmount", order.totalAmount},
            {"idempotencyKey", order.idempotencyKey}, {"refund", encodeRefund(order)}, {"changeHistory",encodeHistory(order)}};
}
} // namespace

ServiceResult decodeState(const QJsonObject &root, bool demo, StateData &output)
{
    const auto version = root.value("schemaVersion").toInt();
    QStringList fields{"schemaVersion", "mode", "revision", "nextOrderSequence", "updatedAt", "orders"};
    if (version >= 3) fields += activityFields;
    const auto error = checkFields(root, fields);
    if (!error.isEmpty())
        return {Code::InvalidData, error};
    if (root.value("mode").toString() != (demo ? "demo" : "local"))
        return {Code::InvalidData, "课程演示与本地订单文件不能混用"};
    StateData data;
    data.revision = root.value("revision").toInteger(-1);
    data.nextOrderSequence = root.value("nextOrderSequence").toInteger(-1);
    if (data.revision < 1 || data.nextOrderSequence < 1 || !root.value("orders").isArray()
        || !parseTime(root.value("updatedAt"), data.updatedAt) || !data.updatedAt.isValid())
        return {Code::InvalidData, "版本计数、下次订单序号、时间或订单数组无效"};
    for (const auto &entry : root.value("orders").toArray()) {
        Order order;
        const auto reason = decodeOrder(entry.toObject(), root.value("schemaVersion").toInt(), order);
        if (!reason.isEmpty())
            return {Code::InvalidData, QString("orders[%1] ").arg(data.orders.size()) + reason};
        data.orders.append(order);
    }
    if (version >= 3) {
        if (auto result = decodeActivity(root, data); !result.ok()) return result;
    }
    output = std::move(data);
    return {Code::Success, {}};
}

QJsonObject encodeState(const StateData &data, bool demo)
{
    QJsonArray orders;
    for (const auto &order : data.orders)
        orders.append(encodeOrder(order));
    QJsonObject root{{"schemaVersion", stateVersion}, {"mode", demo ? "demo" : "local"}, {"revision", data.revision},
            {"nextOrderSequence", data.nextOrderSequence}, {"updatedAt", encodeTime(data.updatedAt)},
            {"orders", orders}};
    encodeActivity(root, data);
    return root;
}
} // namespace rail::json
