// 文件全部放在调用方的 QTemporaryDir 内。固定测试时间使截止边界和跨日测试可重复。
#pragma once
#include "InventoryFixtures.h"
#include "JsonFixtures.h"
#include "infrastructure/ApplicationController.h"
#include <QJsonDocument>

namespace bookingFixture {
using namespace rail;
using Code = ServiceResult::Code;
using inventoryFixture::matrix;

inline QDateTime now()
{
    return QDateTime::fromString("2026-12-18T10:11:12.123+08:00", Qt::ISODateWithMs);
}

inline void install(const QTemporaryDir &dir)
{
    if (!dir.isValid())
        qFatal("测试目录创建失败");
    auto second = inventoryFixture::run("next");
    second.trainNumber = "G202";
    // 在 C 站预留完整 15 分钟，旧夹具的 1 分钟衔接不满足正式换乘约束。
    auto &departure = second.stations[2].departureTime;
    departure = departure.addSecs(14 * 60);
    const auto result = JsonDataStore(dir.path()).saveTrains({inventoryFixture::run(), second});
    if (!result.ok())
        qFatal("%s", qPrintable(result.message));
}

inline BookingRequest request(QString key = "req-1", int people = 1)
{
    BookingRequest input;
    input.legs.append({"run", 0, 3, QDate(2026, 12, 20), {}});
    input.phoneNumber = "13000000000";
    input.idempotencyKey = key;
    input.passengerCount = people;
    for (int i = 1; i <= people; ++i)
        input.passengerNames.append(QString("测试乘客%1").arg(i));
    return input;
}

inline BookingRequest connection()
{
    auto input = request("transfer", 2);
    input.legs[0].toIndex = 2;
    input.legs.append({"next", 2, 3, QDate(2026, 12, 21), {}});
    return input;
}

inline QJsonObject state(const QTemporaryDir &dir)
{
    return QJsonDocument::fromJson(fixture::read(dir, "state.json")).object();
}

inline bool replace(const QTemporaryDir &dir, const QJsonObject &object)
{
    return fixture::write(dir, "state.json", QJsonDocument(object).toJson());
}
} // namespace bookingFixture
