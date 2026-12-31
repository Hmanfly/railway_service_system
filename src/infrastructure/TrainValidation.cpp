// 车次的语义校验。读入和保存都走同一套规则，避免产生无法重新读取的文件。
#include "infrastructure/JsonDataStore.h"

#include <QRegularExpression>
#include <QSet>
#include <limits>

namespace rail {
namespace {

using Code = ServiceResult::Code;

bool validText(const QString &text)
{
    return !text.isEmpty() && text == text.trimmed() && !text.contains(QChar::Null);
}

// 写盘前也要确保偏移量和年份能用版本 1 的格式无损表示。
bool encodableTime(const QDateTime &time)
{
    if (time.isNull())
        return true;
    const int offset = time.offsetFromUtc();
    return time.isValid() && !time.date().toString(Qt::ISODate).isEmpty()
           && offset % 60 == 0 && qAbs(offset) <= 14 * 3600;
}

QString validateStops(const Train &train)
{
    if (train.stations.size() < 2)
        return "stations 至少需要两个站点";
    QSet<QString> names;
    for (qsizetype i = 0; i < train.stations.size(); ++i) {
        const auto &stop = train.stations[i];
        const auto path = QString("stations[%1].").arg(i);
        if (!validText(stop.stationName) || names.contains(stop.stationName))
            return path + "stationName 不能为空、带首尾空白或重复";
        names.insert(stop.stationName);

        // 只有首站可以没有到达时间，只有末站可以没有发车时间。
        if (!encodableTime(stop.arrivalTime))
            return path + "arrivalTime 无法按 ISO 8601 保存";
        if (!encodableTime(stop.departureTime))
            return path + "departureTime 无法按 ISO 8601 保存";
        if (i > 0 && (!stop.arrivalTime.isValid()
                      || stop.arrivalTime <= train.stations[i - 1].departureTime))
            return path + "arrivalTime 必须晚于上一站发车时间";
        if (i + 1 < train.stations.size() && !stop.departureTime.isValid())
            return path + "departureTime 必须有效";
        if (stop.arrivalTime.isValid() && stop.departureTime.isValid()
            && stop.departureTime < stop.arrivalTime)
            return path + "departureTime 不能早于本站到达时间";
    }
    if (train.stations.first().departureTime.date() != train.serviceDate)
        return "serviceDate 与始发站的发车日期不一致";
    return {};
}

QString validateFares(const Train &train)
{
    if (train.segmentFares.size() != train.stations.size() - 1)
        return "segmentFares 数量应等于站点数减一";

    QMap<SeatClass, Money> totals;
    const auto classes = train.segmentFares.first().keys();
    for (qsizetype i = 0; i < train.segmentFares.size(); ++i) {
        const auto &fares = train.segmentFares[i];
        const auto path = QString("segmentFares[%1] ").arg(i);
        if (fares.isEmpty() || fares.keys() != classes)
            return path + "各区间应提供一致且非空的席别票价";
        for (auto it = fares.cbegin(); it != fares.cend(); ++it) {
            const auto key = it.key();
            if (key != SeatClass::Second && key != SeatClass::First && key != SeatClass::Business)
                return path + "包含未知席别";
            // 正价区间的任何子区间和均不超过全程和，累加前检查避免整数溢出。
            if (it.value() <= 0 || it.value() > std::numeric_limits<Money>::max() - totals[key])
                return path + "票价必须为正整数分且全程总额不能溢出";
            totals[key] += it.value();
        }
    }
    return {};
}

QString validateSeats(const Train &train)
{
    QSet<QString> ids;
    QSet<QString> places;
    for (qsizetype i = 0; i < train.seats.size(); ++i) {
        const auto &seat = train.seats[i];
        const auto path = QString("seats[%1].").arg(i);
        if (!validText(seat.seatID) || ids.contains(seat.seatID))
            return path + "seatID 无效或重复";
        ids.insert(seat.seatID);
        if (seat.carriageNumber < 1 || seat.rowNumber < 1 || !validText(seat.seatLabel))
            return path + "carriageNumber、rowNumber 必须为正整数，seatLabel 不能为空";
        const auto place = QString("%1/%2/").arg(seat.carriageNumber).arg(seat.rowNumber)
                           + seat.seatLabel;
        if (places.contains(place))
            return path + "seatLabel 对应的物理座位重复";
        places.insert(place);
        if (!train.segmentFares.first().contains(seat.seatClass))
            return path + "seatClass 缺少对应的区间票价";
        if (seat.seatPosition != SeatPosition::Window && seat.seatPosition != SeatPosition::Aisle
            && seat.seatPosition != SeatPosition::Middle)
            return path + "seatPosition 无效";
    }
    return {};
}

} // namespace

ServiceResult JsonDataStore::validateTrainData(const QVector<Train> &trains)
{
    static const QRegularExpression number("^[A-Z][1-9][0-9]{0,4}\\z");
    QSet<QString> runIDs;
    for (qsizetype i = 0; i < trains.size(); ++i) {
        const auto &train = trains[i];
        const auto path = QString("trains.json 的 trains[%1].").arg(i);
        if (!validText(train.runID))
            return {Code::InvalidID, path + "runID 无效"};
        if (runIDs.contains(train.runID))
            return {Code::DuplicateID, path + "runID 重复，" + train.runID};
        runIDs.insert(train.runID);
        if (!number.match(train.trainNumber).hasMatch())
            return {Code::InvalidData, path + "trainNumber 需为大写字母及 1 至 5 位正整数"};
        if (!train.serviceDate.isValid() || train.serviceDate.toString(Qt::ISODate).isEmpty())
            return {Code::InvalidData, path + "serviceDate 无效"};
        for (auto validate : {validateStops, validateFares, validateSeats}) {
            const auto reason = validate(train);
            if (!reason.isEmpty())
                return {Code::InvalidData, path + reason};
        }
    }
    return {Code::Success, {}};
}

} // namespace rail
