// 版本 1 的车次文件映射。每次解码先构造局部快照，整份数据通过校验后才交付。
#include "infrastructure/JsonDataStore.h"

#include "JsonFile.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QCryptographicHash>
#include <utility>

namespace rail {
namespace {

using Code = ServiceResult::Code;
const QMap<QString, SeatClass> classes{{"second", SeatClass::Second}, {"first", SeatClass::First},
                                      {"business", SeatClass::Business}};
const QMap<QString, SeatPosition> positions{{"window", SeatPosition::Window},
                                           {"aisle", SeatPosition::Aisle},
                                           {"middle", SeatPosition::Middle}};

using json::checkFields;
using json::parseTime;
using json::encodeTime;

QString decodeStop(const QJsonObject &object, StationStop &stop)
{
    const auto error = checkFields(object, {"stationName", "arrivalTime", "departureTime"});
    if (!error.isEmpty())
        return error;
    if (!object.value("stationName").isString())
        return "stationName 必须为字符串";
    stop.stationName = object.value("stationName").toString();
    if (!parseTime(object.value("arrivalTime"), stop.arrivalTime))
        return "arrivalTime 需为带时区的 ISO 8601 时间";
    if (!parseTime(object.value("departureTime"), stop.departureTime))
        return "departureTime 需为带时区的 ISO 8601 时间";
    return {};
}

QString decodeSeat(const QJsonObject &object, Seat &seat)
{
    const auto error = checkFields(object, {"seatID", "carriageNumber", "rowNumber", "seatLabel",
                                            "seatClass", "seatPosition"});
    if (!error.isEmpty())
        return error;
    if (!object.value("seatID").isString() || !object.value("seatLabel").isString())
        return "seatID 和 seatLabel 必须为字符串";
    seat.seatID = object.value("seatID").toString();
    seat.seatLabel = object.value("seatLabel").toString();
    // toInt(-1) 对类型不符、小数及越界值返回非法哨兵，立即拒绝。
    seat.carriageNumber = object.value("carriageNumber").toInt(-1);
    seat.rowNumber = object.value("rowNumber").toInt(-1);
    if (seat.carriageNumber <= 0 || seat.rowNumber <= 0)
        return "carriageNumber 和 rowNumber 必须为正整数";
    const auto type = classes.constFind(object.value("seatClass").toString());
    const auto position = positions.constFind(object.value("seatPosition").toString());
    if (type == classes.cend() || position == positions.cend())
        return "seatClass 或 seatPosition 无效";
    seat.seatClass = type.value();
    seat.seatPosition = position.value();
    return {};
}

QString decodeFares(const QJsonObject &object, QMap<SeatClass, Money> &fares)
{
    for (auto it = object.cbegin(); it != object.cend(); ++it) {
        const auto type = classes.constFind(it.key());
        if (type == classes.cend())
            return "未知席别 " + it.key();
        const auto cents = it.value().toInteger(-1);
        if (!it.value().isDouble() || cents <= 0)
            return it.key() + " 票价必须为正整数分";
        fares.insert(type.value(), cents);
    }
    return {};
}

// 三种有序数组共用字段定位逻辑，错误消息始终带数组下标。
template<typename T>
QString decodeArray(const QJsonObject &object, const QString &name, QVector<T> &items,
                    QString (*decode)(const QJsonObject &, T &))
{
    if (!object.value(name).isArray())
        return name + " 必须为数组";
    const auto array = object.value(name).toArray();
    items.reserve(array.size());
    for (qsizetype i = 0; i < array.size(); ++i) {
        const auto path = name + "[" + QString::number(i) + "]";
        if (!array[i].isObject())
            return path + " 必须为对象";
        T item;
        const auto error = decode(array[i].toObject(), item);
        if (!error.isEmpty())
            return path + "." + error;
        items.append(std::move(item));
    }
    return {};
}

QString decodeTrain(const QJsonObject &object, Train &train)
{
    auto error = checkFields(object, {"runID", "trainNumber", "serviceDate", "stations",
                                      "segmentFares", "seats"});
    if (!error.isEmpty())
        return error;
    for (const QString key : {"runID", "trainNumber", "serviceDate"}) {
        if (!object.value(key).isString())
            return key + " 必须为字符串";
    }
    train.runID = object.value("runID").toString();
    train.trainNumber = object.value("trainNumber").toString();
    const auto date = object.value("serviceDate").toString();
    train.serviceDate = QDate::fromString(date, Qt::ISODate);
    if (!train.serviceDate.isValid() || train.serviceDate.toString(Qt::ISODate) != date)
        return "serviceDate 需为有效的 YYYY-MM-DD 日期";

    error = decodeArray(object, "stations", train.stations, decodeStop);
    if (error.isEmpty())
        error = decodeArray(object, "segmentFares", train.segmentFares, decodeFares);
    if (error.isEmpty())
        error = decodeArray(object, "seats", train.seats, decodeSeat);
    return error;
}

ServiceResult readTrains(const QString &path, QVector<Train> &output, QByteArray *original = nullptr,QJsonArray *logs=nullptr)
{
    QJsonObject root;
    if (auto result = json::readObject(path, root, original); !result.ok())
        return result;

    QVector<Train> candidate;
    const auto journal=root.take("maintenance");
    if (!journal.isUndefined() && !journal.isArray()) return {Code::InvalidData,"维护记录类型无效"};
    QSet<QString> ids;
    for (const auto &entry:journal.toArray()) {
        const auto item=entry.toObject();
        const auto id=item["id"].toString();
        QDateTime when;
        if (id.isEmpty() || ids.contains(id) || !parseTime(item["time"],when) || !when.isValid()
            || item["action"].toString().isEmpty() || item["runs"].toArray().isEmpty()
            || item["revision"].toInteger(-1)<0 || item["schemaVersion"].toInt()!=1)
            return {Code::InvalidData,"维护记录无效或重复"};
        for (const auto &run:item["runs"].toArray())
            if (run.toString().trimmed().isEmpty()) return {Code::InvalidData,"维护记录缺失运行实例"};
        ids.insert(id);
    }
    auto error = checkFields(root, {"schemaVersion", "trains"});
    if (error.isEmpty())
        error = decodeArray(root, "trains", candidate, decodeTrain);
    if (!error.isEmpty())
        return {Code::InvalidData, "trains.json 的 " + error};
    if (auto check = JsonDataStore::validateTrainData(candidate); !check.ok())
        return check;
    if (logs) *logs=journal.toArray();
    output = std::move(candidate);
    return {Code::Success, {}};
}

QJsonObject encodeTrain(const Train &train)
{
    QJsonArray stops;
    for (const auto &stop : train.stations) {
        stops.append(QJsonObject{{"stationName", stop.stationName},
                                 {"arrivalTime", encodeTime(stop.arrivalTime)},
                                 {"departureTime", encodeTime(stop.departureTime)}});
    }
    QJsonArray fares;
    for (const auto &segment : train.segmentFares) {
        QJsonObject prices;
        for (auto it = segment.cbegin(); it != segment.cend(); ++it)
            prices.insert(classes.key(it.key()), it.value());
        fares.append(prices);
    }
    // 本文件只记录座位定义，绝不写入运行期间的 occupiedByOrderID。
    QJsonArray seats;
    for (const auto &seat : train.seats) {
        seats.append(QJsonObject{{"seatID", seat.seatID}, {"carriageNumber", seat.carriageNumber},
                                 {"rowNumber", seat.rowNumber}, {"seatLabel", seat.seatLabel},
                                 {"seatClass", classes.key(seat.seatClass)},
                                 {"seatPosition", positions.key(seat.seatPosition)}});
    }
    return {{"runID", train.runID}, {"trainNumber", train.trainNumber},
            {"serviceDate", train.serviceDate.toString(Qt::ISODate)},
            {"stations", stops}, {"segmentFares", fares}, {"seats", seats}};
}

} // namespace

ServiceResult JsonDataStore::readPlans(const QString &path,QVector<Train> &out,QByteArray *bytes,QJsonArray *journal)
{
    return readTrains(path,out,bytes,journal);
}

QJsonObject JsonDataStore::encodePlans(const QVector<Train> &plans,const QJsonArray &journal)
{
    QJsonArray entries;
    for (const auto &train:plans) entries.append(encodeTrain(train));
    QJsonObject root{{"schemaVersion",schemaVersion},{"trains",entries}};
    if (!journal.isEmpty()) root.insert("maintenance",journal);
    return root;
}

ServiceResult JsonDataStore::loadTrains(QVector<Train> &output) const
{
    return readTrains(m_directory.filePath("trains.json"), output);
}

ServiceResult JsonDataStore::loadTrains(QVector<Train> &output, QByteArray &digest) const
{
    QByteArray original;
    auto result = readTrains(m_directory.filePath("trains.json"), output, &original);
    if (result.ok())
        digest = QCryptographicHash::hash(original, QCryptographicHash::Sha256);
    return result;
}

ServiceResult JsonDataStore::saveTrains(const QVector<Train> &trains) const
{
    if (auto check = validateTrainData(trains); !check.ok())
        return check;
    const auto path = m_directory.filePath("trains.json");
    QVector<Train> previous;
    QByteArray original;
    const auto read = readTrains(path, previous, &original);
    if (!read.ok() && read.code != Code::NotFound)
        return read;

    if (QJsonDocument::fromJson(original).object().contains("maintenance"))
        return {Code::InUse,"此目录已启用维护日志，请从车次管理提交"};
    return json::saveObject(path,encodePlans(trains),original);
}

} // namespace rail
