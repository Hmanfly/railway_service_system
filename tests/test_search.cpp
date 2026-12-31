// 仅在内存中验证方向、日期、分段票价、区间库存和自定义链表四种稳定排序。
#include "services/TrainSearchService.h"
#include "managers/SeatAllocator.h"

#include <QTest>
#include <limits>
#include <utility>

using namespace rail;

namespace {

const QDate travelDay(2026, 12, 20);
const TrainSearchQuery direct{"甲", "丙", travelDay};

Train makeRun(const QString &id, int startMinutes = 0, int duration = 70, Money fare = 3000)
{
    Train train;
    train.runID = id;
    train.trainNumber = "G101";
    train.serviceDate = travelDay;
    auto start = QDateTime::fromString("2026-12-20T23:30:00+08:00", Qt::ISODate);
    start = start.addSecs(startMinutes * 60);
    train.stations = {{"甲", {}, start},
                      {"乙", start.addSecs(35 * 60), start.addSecs(40 * 60)},
                      {"丙", start.addSecs(duration * 60), {}}};
    train.segmentFares = {{{SeatClass::Second, 1000}, {SeatClass::First, 2300}},
                          {{SeatClass::Second, fare - 1000}, {SeatClass::First, 2700}}};
    // 原时刻表夹具补上独立物理座位，原有日期、票价及排序断言保留。
    train.seats = {{"A", 1, 1, "A", SeatClass::Second, SeatPosition::Window, {}},
                   {"C", 1, 1, "C", SeatClass::Second, SeatPosition::Aisle, {}},
                   {"F", 2, 1, "F", SeatClass::First, SeatPosition::Window, {}}};
    if (!SeatAllocator::initializeInventory(train).ok())
        qFatal("车次查询夹具初始化失败");
    return train;
}

QStringList ids(const QVector<TrainSearchResult> &results)
{
    QStringList values;
    for (const auto &item : results)
        values.append(item.runID);
    return values;
}

} // namespace

class SearchTest : public QObject {
    Q_OBJECT

private slots:
    void directAcrossMidnight()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(makeRun("night")).ok());
        QVector<TrainSearchResult> rows;
        QVERIFY(TrainSearchService(manager).searchDirectTrains(direct, rows).ok());
        QCOMPARE(rows.size(), 1);
        const auto &row = rows.first();
        QCOMPARE(row.runID, QString("night"));
        QCOMPARE(row.trainNumber, QString("G101"));
        QCOMPARE(row.fromStation, QString("甲"));
        QCOMPARE(row.toStation, QString("丙"));
        QCOMPARE(row.fromIndex, 0);
        QCOMPARE(row.toIndex, 2);
        QCOMPARE(row.departureTime.time(), QTime(23, 30));
        QCOMPARE(row.arrivalTime.time(), QTime(0, 40));
        QCOMPARE(row.arrivalTime.date(), travelDay.addDays(1));
        QCOMPARE(row.durationMinutes, 70.0);
        QCOMPARE(row.totalFare, 3000);
    }

    void intermediateStopUsesBoardingDay()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(makeRun("night")).ok());
        TrainSearchService service(manager);
        QVector<TrainSearchResult> rows;
        QVERIFY(service.searchDirectTrains({"乙", "丙", travelDay}, rows).ok());
        QVERIFY(rows.isEmpty());
        QVERIFY(service.searchDirectTrains({" 乙 ", "丙", travelDay.addDays(1)}, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].fromIndex, 1);
        QCOMPARE(rows[0].durationMinutes, 30.0);
        QCOMPARE(rows[0].totalFare, 2000);
    }

    void onlySelectedSegmentsAndClass()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(makeRun("one")).ok());
        TrainSearchService service(manager);
        QVector<TrainSearchResult> rows;
        QVERIFY(service.searchDirectTrains({"甲", "乙", travelDay, SeatClass::First}, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().totalFare, 2300);
        QVERIFY(service.searchDirectTrains({"甲", "丙", travelDay, SeatClass::Business}, rows).ok());
        QVERIFY(rows.isEmpty());
    }

    void noMatchingTrain_data()
    {
        QTest::addColumn<QString>("from");
        QTest::addColumn<QString>("to");
        QTest::addColumn<QDate>("day");
        QTest::newRow("unknown-start") << QString("丁") << QString("丙") << travelDay;
        QTest::newRow("unknown-end") << QString("甲") << QString("丁") << travelDay;
        QTest::newRow("backwards") << QString("丙") << QString("甲") << travelDay;
        QTest::newRow("wrong-day") << QString("甲") << QString("丙") << travelDay.addDays(1);
    }

    void noMatchingTrain()
    {
        QFETCH(QString, from);
        QFETCH(QString, to);
        QFETCH(QDate, day);
        TrainManager manager;
        QVERIFY(manager.addTrain(makeRun("one")).ok());
        QVector<TrainSearchResult> rows(1);
        QVERIFY(TrainSearchService(manager).searchDirectTrains({from, to, day}, rows).ok());
        QVERIFY(rows.isEmpty());
    }

    void invalidQueries()
    {
        TrainManager manager;
        TrainSearchService service(manager);
        QVector<TrainSearchResult> rows;
        for (const auto &query : QVector<TrainSearchQuery>{{"甲", "甲", travelDay},
                                                          {" ", "乙", travelDay}, {"甲", "乙", {}}}) {
            const auto check = service.searchDirectTrains(query, rows);
            QCOMPARE(check.code, ServiceResult::Code::InvalidQuery);
            QVERIFY(!check.message.isEmpty());
            QVERIFY(rows.isEmpty());
        }
    }

    void emptyManager()
    {
        TrainManager manager;
        QVector<TrainSearchResult> rows(1);
        QVERIFY(TrainSearchService(manager).searchDirectTrains(direct, rows).ok());
        QVERIFY(rows.isEmpty());
    }

    void stableSort_data()
    {
        QTest::addColumn<int>("mode");
        QTest::addColumn<QStringList>("expected");
        QTest::newRow("departure") << int(TrainSortMode::DepartureTime)
                                   << QStringList{"early", "z", "a", "late"};
        QTest::newRow("duration") << int(TrainSortMode::Duration)
                                  << QStringList{"late", "z", "a", "early"};
        QTest::newRow("price") << int(TrainSortMode::Fare)
                               << QStringList{"z", "a", "early", "late"};
    }

    void stableSort()
    {
        QFETCH(int, mode);
        QFETCH(QStringList, expected);
        TrainManager manager;
        QVERIFY(manager.addTrain(makeRun("z")).ok());
        QVERIFY(manager.addTrain(makeRun("late", 5, 60, 5000)).ok());
        QVERIFY(manager.addTrain(makeRun("early", -10, 80, 4000)).ok());
        QVERIFY(manager.addTrain(makeRun("a")).ok());
        QVector<TrainSearchResult> rows;
        const TrainSearchService service(manager);
        QVERIFY(service.searchDirectTrains(direct, rows, static_cast<TrainSortMode>(mode)).ok());
        QCOMPARE(ids(rows), expected);
        QStringList source;
        for (const auto &train : manager.getAllTrains())
            source.append(train.runID);
        QCOMPARE(source, QStringList({"z", "late", "early", "a"}));
    }

    void actualElapsedTimeWithOffset()
    {
        auto train = makeRun("time");
        train.stations.last().arrivalTime =
            QDateTime::fromString("2026-12-22T01:40:30+09:00", Qt::ISODate);
        TrainManager manager;
        QVERIFY(manager.addTrain(train).ok());
        QVector<TrainSearchResult> rows;
        QVERIFY(TrainSearchService(manager).searchDirectTrains(direct, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().durationMinutes, 1510.5);
    }

    void malformedPriceDoesNotPublishPartialResults()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(makeRun("good")).ok());
        auto invalid = makeRun("bad");
        invalid.segmentFares[0][SeatClass::Second] = std::numeric_limits<Money>::max();
        QVERIFY(manager.addTrain(invalid).ok());
        QVector<TrainSearchResult> rows;
        const auto result = TrainSearchService(manager).searchDirectTrains(direct, rows);
        QCOMPARE(result.code, ServiceResult::Code::InvalidData);
        QVERIFY(rows.isEmpty());
    }

    void availabilityByIntervalAndClass()
    {
        TrainManager manager;
        auto train = makeRun("busy");
        train.seats[0].occupiedByOrderID[1] = "used";
        QVERIFY(manager.addTrain(train).ok());
        TrainSearchService service(manager);
        QVector<TrainSearchResult> rows;
        QVERIFY(service.searchDirectTrains(direct, rows).ok());
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().availableSeatCount, 1);
        QVERIFY(rows.first().satisfiesPassengerCount);
        QVERIFY(service.searchDirectTrains({"甲", "乙", travelDay}, rows).ok());
        QCOMPARE(rows.first().availableSeatCount, 2);
        QVERIFY(service.searchDirectTrains({"甲", "乙", travelDay, SeatClass::First}, rows).ok());
        QCOMPARE(rows.first().availableSeatCount, 1);
        QCOMPARE(manager.findTrain("busy")->seats[0].occupiedByOrderID, QStringList({"", "used"}));
    }

    void filterBeforeAvailabilitySort()
    {
        TrainManager manager;
        auto low = makeRun("low");
        low.seats.first().occupiedByOrderID[0] = "one";
        QVERIFY(manager.addTrain(low).ok());
        QVERIFY(manager.addTrain(makeRun("z")).ok());
        QVERIFY(manager.addTrain(makeRun("a")).ok());
        const TrainSearchService service(manager);
        QVector<TrainSearchResult> rows;
        auto query = direct;
        QVERIFY(service.searchDirectTrains(query, rows, TrainSortMode::Availability).ok());
        QCOMPARE(ids(rows), QStringList({"z", "a", "low"}));
        query.passengerCount = 2;
        QVERIFY(service.searchDirectTrains(query, rows, TrainSortMode::Availability).ok());
        QCOMPARE(ids(rows), QStringList({"z", "a"}));
        query.passengerCount = 0;
        QCOMPARE(service.searchDirectTrains(query, rows).code, ServiceResult::Code::InvalidQuery);
    }

    void soldOutOnlyInTimetable()
    {
        TrainManager manager;
        auto sold = makeRun("sold");
        sold.seats[0].occupiedByOrderID[0] = "A";
        sold.seats[1].occupiedByOrderID[1] = "B";
        QVERIFY(manager.addTrain(sold).ok());
        auto empty = makeRun("empty");
        empty.seats.clear();
        QVERIFY(manager.addTrain(empty).ok());
        TrainSearchService service(manager);
        QVector<TrainSearchResult> rows;
        QVERIFY(service.searchDirectTrains(direct, rows).ok());
        QVERIFY(rows.isEmpty());
        auto query = direct;
        query.mode = TrainSearchMode::Timetable;
        QVERIFY(service.searchDirectTrains(query, rows).ok());
        QCOMPARE(rows.size(), 2);
        for (const auto &item : std::as_const(rows)) {
            QCOMPARE(item.availableSeatCount, 0);
            QVERIFY(!item.satisfiesPassengerCount);
        }
    }

    void uninitializedIsNeverFree()
    {
        TrainManager manager;
        auto unready = makeRun("pending");
        unready.seats[0].occupiedByOrderID.clear();
        QVERIFY(manager.addTrain(unready).ok());
        for (auto mode : {TrainSearchMode::AvailableOnly, TrainSearchMode::Timetable}) {
            auto query = direct;
            query.mode = mode;
            QVector<TrainSearchResult> rows;
            QCOMPARE(TrainSearchService(manager).searchDirectTrains(query, rows).code,
                     ServiceResult::Code::InventoryUnavailable);
            QVERIFY(rows.isEmpty());
        }
    }

    void optionalFilterReceivesExactInterval()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(makeRun("one")).ok());
        bool called = false;
        TrainSearchService service(manager, [&](const Train &train, int from, int to, SeatClass type) {
            called = train.runID == "one" && from == 1 && to == 2 && type == SeatClass::Second;
            return false;
        });
        QVector<TrainSearchResult> rows;
        QVERIFY(service.searchDirectTrains({"乙", "丙", travelDay.addDays(1)}, rows).ok());
        QVERIFY(called && rows.isEmpty());
    }
};

QTEST_APPLESS_MAIN(SearchTest)
#include "test_search.moc"
