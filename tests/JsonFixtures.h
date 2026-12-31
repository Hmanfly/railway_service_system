// 独立构造的版本 1 测试输入，只允许写入调用方的 QTemporaryDir。
#pragma once

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTemporaryDir>

namespace fixture {

inline bool write(const QTemporaryDir &directory, const QString &name, const QByteArray &data)
{
    if (!directory.isValid())
        return false;
    QSaveFile file(directory.filePath(name));
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

inline QByteArray read(const QTemporaryDir &directory, const QString &name)
{
    QFile file(directory.filePath(name));
    return directory.isValid() && file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

inline QJsonObject train()
{
    return QJsonDocument::fromJson(R"({
        "runID":"night-1", "trainNumber":"G101", "serviceDate":"2026-12-20",
        "stations":[
            {"stationName":"甲站","arrivalTime":null,"departureTime":"2026-12-20T23:30:00+08:00"},
            {"stationName":"乙站","arrivalTime":"2026-12-21T00:05:00+08:00","departureTime":"2026-12-21T00:10:00+08:00"},
            {"stationName":"丙站","arrivalTime":"2026-12-21T00:40:00+08:00","departureTime":null}
        ],
        "segmentFares":[{"second":1250,"first":2000},{"second":1750,"first":2500}],
        "seats":[
            {"seatID":"1-1A","carriageNumber":1,"rowNumber":1,"seatLabel":"A","seatClass":"second","seatPosition":"window"},
            {"seatID":"2-1C","carriageNumber":2,"rowNumber":1,"seatLabel":"C","seatClass":"first","seatPosition":"aisle"}
        ]
    })").object();
}

inline QByteArray trains(const QJsonArray &items, int version = 1)
{
    return QJsonDocument(QJsonObject{{"schemaVersion", version}, {"trains", items}}).toJson();
}

inline QByteArray settings()
{
    return R"({"schemaVersion":1,"maxTransfers":2,"minTransferMinutes":10,
        "maxWaitMinutes":100,"departureCutoffMinutes":20,"maxSearchResults":12,
        "animationEnabled":false,"theme":"dark"})";
}

} // namespace fixture
