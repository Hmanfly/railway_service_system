// 查询与交易之间只传递不可变的行程内容，不向交易传 UI 行号或借用的图节点。
#pragma once
#include "services/BookingService.h"

namespace rail::journey {
// 从查询路线生成购票及候补共用请求，联络人由调用方填入。
BookingRequest fromRoute(const TransferRoute &route, const QString &key);
// 检查运行实例、最短间隔、站点、票价与报价快照。余票和截止时间由对应服务复核。
ServiceResult validate(const BookingRequest &request, const TrainManager &trains, const SystemSettings &settings);
QByteArray fingerprint(const BookingRequest &request, const QByteArray &trainDigest);
// 仅对与原成交事实一致的订单重放回执，不能用重放绕过身份和行程检查。
bool matches(const BookingRequest &request, const Order &order, const BookingPreview *shown);
} // namespace rail::journey
