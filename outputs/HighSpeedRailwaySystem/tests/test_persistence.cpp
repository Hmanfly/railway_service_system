// 车次文件的独立输入、完整往返、字段校验和失败保护。所有路径均位于临时目录。
#include "JsonFixtures.h"
#include "infrastructure/JsonDataStore.h"

#include <QTest>
#include <limits>

using namespace rail;
using Code = ServiceResult::Code;

namespace {

QJsonObject changeItem(const QString &arrayKey, int index, const QString &field, QJsonValue value)
{
    auto train = fixture::train();
    auto items = train.value(arrayKey).toArray();
    auto item = items.at(index).toObject();
    item.insert(field, value);
    items[index] = item;
    train.insert(arrayKey, items);
    return train;
}

} // namespace

class PersistenceTest : public QObject {
    Q_OBJECT

private slots:
    void readIndependentInput()
    {
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "trains.json", fixture::trains({fixture::train()})));
        QVector<Train> records;
        auto result = JsonDataStore(dir.path()).loadTrains(records);
        QVERIFY2(result.ok(), qPrintable(result.message));
        QCOMPARE(records.size(), 1);
        const auto &train = records.first();
        QCOMPARE(train.serviceDate, QDate(2026, 12, 20));
        QCOMPARE(train.stations.size(), 3);
        QCOMPARE(train.stations[1].stationName, QString("乙站"));
        QCOMPARE(train.stations.last().arrivalTime.date(), QDate(2026, 12, 21));
        QCOMPARE(train.stations.last().arrivalTime.offsetFromUtc(), 8 * 3600);
        QCOMPARE(train.seats[1].seatPosition, SeatPosition::Aisle);
        QCOMPARE(train.segmentFares[1].value(SeatClass::Second), 1750);
        QVERIFY(train.seats.first().occupiedByOrderID.isEmpty());
    }

    void saveReloadAndBackup()
    {
        QTemporaryDir dir;
        auto input = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", input));
        JsonDataStore store(dir.path());
        QVector<Train> records;
        QVERIFY(store.loadTrains(records).ok());
        records.first().seats.first().occupiedByOrderID = {"private-order", ""};
        auto second = records.first();
        second.runID = "next-day";
        second.serviceDate = second.serviceDate.addDays(1);
        for (auto &stop : second.stations) {
            stop.arrivalTime = stop.arrivalTime.addDays(1);
            stop.departureTime = stop.departureTime.addDays(1);
        }
        second.stations[1].arrivalTime = second.stations[1].arrivalTime.addMSecs(123);
        records.append(second);
        QVERIFY(store.saveTrains(records).ok());
        const auto bytes = fixture::read(dir, "trains.json");
        QVERIFY(!bytes.contains("occupiedByOrderID") && !bytes.contains("private-order"));
        const auto root = QJsonDocument::fromJson(bytes).object();
        QCOMPARE(root.value("schemaVersion").toInt(), 1);
        QCOMPARE(root.value("trains").toArray().first().toObject(), fixture::train());
        QCOMPARE(fixture::read(dir, "backup/trains.json"), input);
        QVector<Train> restored;
        QVERIFY(JsonDataStore(dir.path()).loadTrains(restored).ok());
        QCOMPARE(restored.size(), 2);
        QCOMPARE(restored.last().runID, second.runID);
        QCOMPARE(restored.last().stations[1].arrivalTime, second.stations[1].arrivalTime);
        QCOMPARE(restored.last().segmentFares, second.segmentFares);
        QVERIFY(restored.last().seats.first().occupiedByOrderID.isEmpty());
    }

    void largeIntegerFareRemainsExact()
    {
        QTemporaryDir dir;
        const auto original = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", original));
        JsonDataStore store(dir.path());
        QVector<Train> records;
        QVERIFY(store.loadTrains(records).ok());
        const Money cents = 9007199254740993LL; // 大于 double 可以逐个表示的最大连续整数。
        records.first().segmentFares.first()[SeatClass::Second] = cents;
        QVERIFY(store.saveTrains(records).ok());
        QVector<Train> restored;
        QVERIFY(store.loadTrains(restored).ok());
        QCOMPARE(restored.first().segmentFares.first().value(SeatClass::Second), cents);
    }

    void missingIsDifferentFromEmpty()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        JsonDataStore store(dir.filePath("new-directory"));
        QVector<Train> records(1);
        QCOMPARE(store.loadTrains(records).code, Code::NotFound);
        QCOMPARE(records.size(), 1);
        QVERIFY(store.saveTrains({}).ok());
        QVERIFY(store.loadTrains(records).ok());
        QVERIFY(records.isEmpty());
    }

    void directoryInsteadOfFile()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QVERIFY(QDir(dir.path()).mkdir("trains.json"));
        JsonDataStore store(dir.path());
        QVector<Train> records;
        QCOMPARE(store.loadTrains(records).code, Code::ReadError);
        QVERIFY(!store.saveTrains({}).ok());
        QVERIFY(QFileInfo(dir.filePath("trains.json")).isDir());
    }

    void invalidInput_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::addColumn<QString>("field");
        const auto train = fixture::train();
        QTest::newRow("syntax") << QByteArray("{bad") << QString("解析");
        QTest::newRow("root-array") << QByteArray("[]") << QString("根节点");
        QTest::newRow("no-version") << QByteArray("{}") << QString("schemaVersion");
        QTest::newRow("future") << fixture::trains({}, 2) << QString("schemaVersion");
        QTest::newRow("bad-version-type") << QByteArray(R"({"schemaVersion":"1","trains":[]})")
                                           << QString("schemaVersion");
        QTest::newRow("duplicate-run") << fixture::trains({train, train}) << QString("runID");
        QTest::newRow("not-object") << fixture::trains({123}) << QString("trains[0]");

        const auto bad = [](const char *name, const QJsonObject &item, const QString &field) {
            QTest::newRow(name) << fixture::trains({item}) << field;
        };
        const auto replace = [&](const char *name, const QString &key, const QJsonValue &value) {
            auto changed = train;
            changed.insert(key, value);
            bad(name, changed, key);
        };
        replace("missing", "runID", QJsonValue::Undefined);
        replace("blank", "runID", " ");
        replace("type", "trainNumber", 101);
        replace("number", "trainNumber", "G-0");
        replace("date", "serviceDate", "2026-02-30");
        replace("different-day", "serviceDate", "2026-12-21");
        replace("stations", "stations", QJsonArray{});
        replace("seats-type", "seats", false);
        replace("count", "segmentFares", QJsonArray{QJsonObject{{"second", 1}}});
        bad("duplicate-seat", changeItem("seats", 1, "seatID", "1-1A"), "seatID");
        bad("row-type", changeItem("seats", 0, "rowNumber", 1.2), "rowNumber");
        bad("unknown-class", changeItem("seats", 0, "seatClass", "invalid"), "seatClass");
        bad("duplicate-station", changeItem("stations", 1, "stationName", "甲站"), "stationName");
        bad("no-arrival", changeItem("stations", 1, "arrivalTime", QJsonValue::Null), "arrivalTime");
        bad("invalid-time", changeItem("stations", 1, "arrivalTime", "not-a-time"), "arrivalTime");
        bad("no-zone", changeItem("stations", 2, "arrivalTime", "2026-12-21T00:40:00"), "arrivalTime");
        bad("reverse", changeItem("stations", 1, "arrivalTime", "2026-12-20T23:00:00+08:00"), "arrivalTime");
        bad("negative-stop", changeItem("stations", 1, "departureTime", "2026-12-21T00:00:00+08:00"), "departureTime");
        bad("negative", changeItem("segmentFares", 0, "second", -5), "segmentFares");
        bad("fraction", changeItem("segmentFares", 0, "second", 1.25), "segmentFares");
        bad("price-type", changeItem("segmentFares", 0, "second", "2"), "segmentFares");
        bad("class-gap", changeItem("segmentFares", 0, "first", QJsonValue::Undefined), "segmentFares");
    }

    void invalidInput()
    {
        QFETCH(QByteArray, bytes);
        QFETCH(QString, field);
        QTemporaryDir dir;
        QVERIFY(fixture::write(dir, "trains.json", bytes));
        JsonDataStore store(dir.path());
        QVector<Train> existing(1);
        existing[0].runID = "keep";
        const auto result = store.loadTrains(existing);
        QVERIFY(!result.ok());
        QVERIFY2(result.message.contains(field), qPrintable(result.message));
        QCOMPARE(existing.size(), 1);
        QCOMPARE(existing[0].runID, QString("keep"));
        QVERIFY(!store.saveTrains({}).ok());
        QCOMPARE(fixture::read(dir, "trains.json"), bytes);
    }

    void invalidSnapshotCannotReplaceGoodFile()
    {
        QTemporaryDir dir;
        const auto bytes = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", bytes));
        JsonDataStore store(dir.path());
        QVector<Train> records;
        QVERIFY(store.loadTrains(records).ok());
        QCOMPARE(store.saveTrains({records.first(), records.first()}).code, Code::DuplicateID);
        records.first().segmentFares[0][SeatClass::Second] = std::numeric_limits<Money>::max();
        QCOMPARE(store.saveTrains(records).code, Code::InvalidData);
        QCOMPARE(fixture::read(dir, "trains.json"), bytes);
    }

    void unrepresentableOffsetProtectsOriginal()
    {
        QTemporaryDir dir;
        const auto bytes = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", bytes));
        JsonDataStore store(dir.path());
        QVector<Train> records;
        QVERIFY(store.loadTrains(records).ok());
        auto &arrival = records.first().stations.last().arrivalTime;
        arrival = arrival.toOffsetFromUtc(8 * 3600 + 1);
        QCOMPARE(store.saveTrains(records).code, Code::InvalidData);
        QCOMPARE(fixture::read(dir, "trains.json"), bytes);
    }

    void backupFailureProtectsOriginal()
    {
        QTemporaryDir dir;
        const auto original = fixture::trains({fixture::train()});
        QVERIFY(fixture::write(dir, "trains.json", original));
        QVERIFY(fixture::write(dir, "backup", "occupied"));
        QCOMPARE(JsonDataStore(dir.path()).saveTrains({}).code, Code::WriteError);
        QCOMPARE(fixture::read(dir, "trains.json"), original);
    }
};

QTEST_APPLESS_MAIN(PersistenceTest)
#include "test_persistence.moc"
