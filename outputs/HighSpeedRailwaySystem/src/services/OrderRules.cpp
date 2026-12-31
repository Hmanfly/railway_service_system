// 直达查询、订单预览及库存重建共用的金额、联系信息及完整性规则。
#include "services/OrderRules.h"
#include <QRegularExpression>
#include <limits>
#include "services/ChangeRules.h"

namespace rail::orders {
using Code = ServiceResult::Code;

// 同车直达的票价覆盖 [from, to)。区间 i 是 i 站至 i+1 站，不能把下车后的区间算入。
ServiceResult sumFare(const Train &train, int from, int to, SeatClass seatClass, Money &total)
{
    if (from < 0 || from >= to || to >= train.stations.size())
        return {Code::InvalidInterval, "乘车区间越界或顺序错误"};
    if (train.segmentFares.size() != train.stations.size() - 1)
        return {Code::InvalidData, train.runID + " 的区间票价数量不正确"};
    total = 0;
    for (int i = from; i < to; ++i) {
        const auto &fares = train.segmentFares[i];
        const auto price = fares.constFind(seatClass);
        if (price == fares.cend())
            return {Code::NotFound, "该车次未提供所选席别"};
        if (*price <= 0 || *price > std::numeric_limits<Money>::max() - total)
            return {Code::InvalidData, train.runID + " 的票价无效或总额溢出"};
        total += *price;
    }
    return {Code::Success, {}};
}

// 检查后再乘加，避免先发生有符号溢出。失败时不交付部分金额。
ServiceResult totalPrice(const QVector<OrderLeg> &legs, int count, Money &total)
{
    if (count <= 0 || legs.isEmpty())
        return {Code::InvalidData, "行程或人数无效"};
    Money result = 0;
    for (const auto &leg : legs) {
        if (leg.farePerTicket <= 0 || leg.farePerTicket > (std::numeric_limits<Money>::max() - result) / count)
            return {Code::InvalidData, "单人票价非正或总金额超出范围"};
        result += leg.farePerTicket * count;
    }
    total = result;
    return {Code::Success, {}};
}

bool validIdentifier(const QString &id)
{
    return !id.isEmpty() && id == id.trimmed() && !id.contains(QChar::Null);
}

ServiceResult passengers(const QString &phone, const QStringList &names, int count, const QString &key)
{
    static const QRegularExpression mobile(R"(^1[0-9]{10}\z)");
    if (count <= 0 || count > maxPassengers || names.size() != count)
        return {Code::InvalidData, "乘客名单须与购票人数一致，每单支持 1 至 99 人"};
    if (!mobile.match(phone).hasMatch())
        return {Code::InvalidData, "请输入 1 开头的 11 位联系手机号"};
    if (!validIdentifier(key))
        return {Code::InvalidID, "幂等请求标识缺失或无效"};
    static const QRegularExpression controls(R"([\p{Cc}\p{Zl}\p{Zp}])");
    for (const auto &name : names) {
        if (name.isEmpty() || name != name.trimmed() || name.size() > 64 || controls.match(name).hasMatch())
            return {Code::InvalidData, "请填写每一位乘客姓名，长度为 1 至 64 个字符"};
    }
    return {Code::Success, {}};
}

// 历史状态也要能完整展示。站点、座位、席别和衔接在恢复服务取得车次后再核对。
ServiceResult validate(const Order &order)
{
    if (!validIdentifier(order.orderID))
        return {Code::InvalidID, "订单号为空或无效"};
    if (!occupiesInventory(order.status) && order.status != OrderStatus::CANCELLED
        && order.status != OrderStatus::REFUNDED)
        return {Code::InvalidData, "未知订单状态"};
    if ((order.refund || order.legacyRefund) && order.status != OrderStatus::REFUNDED)
        return {Code::InvalidData, "非退票订单不能有退票凭证或历史退票标记"};
    if (order.refund) {
        const auto &record = *order.refund;
        if (order.legacyRefund || !validIdentifier(record.refundID) || record.orderID != order.orderID
            || !validIdentifier(record.idempotencyKey))
            return {Code::InvalidID, "退票编号、关联订单或退票请求标识无效"};
        if (record.refundAmount <= 0 || record.refundAmount != order.totalAmount
            || record.refundedTicketCount != order.ticketCount)
            return {Code::InvalidData, "整单退款金额或退票人数与原订单不一致"};
        if (!record.refundTime.isValid() || record.refundTime != order.updatedAt)
            return {Code::InvalidData, "退票时间与订单更新时间不一致"};
    }
    if (order.expectedLegCount <= 0 || order.expectedLegCount != order.legs.size())
        return {Code::InvalidData, "实际行程与下单时记录的段数不符"};
    if (!order.createTime.isValid() || !order.updatedAt.isValid() || order.updatedAt < order.createTime)
        return {Code::InvalidData, "订单创建或更新时间无效"};
    if (!changes::validHistory(order))
        return {Code::InvalidData, "改签行程、金额、版本或结算记录不一致"};
    auto result = passengers(order.phoneNumber, order.passengerNames, order.ticketCount, order.idempotencyKey);
    if (!result.ok())
        return result;
    Money total = 0;
    if (auto check = totalPrice(order.legs, order.ticketCount, total); !check.ok())
        return check;
    if (order.totalAmount != total)
        return {Code::InvalidData, "订单总金额与票数和各段票价不符"};
    return {Code::Success, {}};
}

ServiceResult connectStops(const StationStop &arrival, const StationStop &departure)
{
    if (arrival.stationName.isEmpty() || arrival.stationName != departure.stationName)
        return {Code::InvalidData, "相邻行程未衔接，请检查是否缺少行程段"};
    if (!arrival.arrivalTime.isValid() || !departure.departureTime.isValid()
        || arrival.arrivalTime > departure.departureTime)
        return {Code::InvalidData, "相邻行程到发时间缺失或倒置"};
    return {Code::Success, {}};
}

} // namespace rail::orders
