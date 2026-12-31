// 由真实管理器值建图，逐条检查区间、单价、实际时间和异常时的旧图保护。
#include "InventoryFixtures.h"
#include "services/GraphBuilder.h"
#include <QTest>
#include <limits>
using namespace inventoryFixture;
class GraphBuilderTest : public QObject {
    Q_OBJECT
private slots:
    void allIntervals()
    {
        TrainManager manager;
        auto train = run();
        train.segmentFares[1][SeatClass::First] = 320;
        QVERIFY(manager.addTrain(train).ok());
        StationGraph graph;
        QVERIFY(GraphBuilder::build(manager, SeatClass::First, graph).ok());
        QCOMPARE(graph.edgeCount(), 6);
        QCOMPARE(graph.stationCount(), 4);
        QStringList seen;
        for (const auto &stop : train.stations) {
            graph.station(stop.stationName)->outgoing.forEach([&](const TrainEdge &edge) {
                const auto &leg = edge.leg;
                QCOMPARE(leg.trainRunID, train.runID);
                QCOMPARE(edge.trainNumber, train.trainNumber);
                QCOMPARE(edge.seatClass, SeatClass::First);
                QCOMPARE(leg.departureTime, train.stations.at(leg.fromIndex).departureTime);
                QCOMPARE(leg.arrivalTime, train.stations.at(leg.toIndex).arrivalTime);
                seen << leg.fromStation + leg.toStation + QString::number(leg.fare);
            });
        }
        QCOMPARE(seen, QStringList({"AB200","AC520","AD720","BC320","BD520","CD200"}));
    }
    void sharedStations()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        auto other = run("tomorrow");
        other.serviceDate = other.serviceDate.addDays(1);
        for (auto &station : other.stations) {
            station.departureTime = station.departureTime.addDays(1);
            station.arrivalTime = station.arrivalTime.addDays(1);
        }
        QVERIFY(manager.addTrain(other).ok());
        StationGraph graph;
        QVERIFY(GraphBuilder::build(manager, SeatClass::Business, graph).ok());
        QCOMPARE(graph.stationCount(), 4);
        QCOMPARE(graph.edgeCount(), 12);
        QCOMPARE(graph.station("B")->outgoing.size(), 4u);
        QVERIFY(graph.station("D")->outgoing.empty());
    }
    void emptyAndMissingClass()
    {
        auto train = run();
        for (auto &fare : train.segmentFares) fare.remove(SeatClass::Business);
        train.seats.removeLast();
        StationGraph graph;
        QVERIFY(GraphBuilder::build({train}, SeatClass::Business, graph).ok());
        QCOMPARE(graph.stationCount(), 4);
        QCOMPARE(graph.edgeCount(), 0);
        QVERIFY(GraphBuilder::build(TrainManager{}, SeatClass::First, graph).ok());
        QCOMPARE(graph.stationCount(), 0);
    }
    void reject_data()
    {
        QTest::addColumn<QString>("kind");
        for (const auto *kind : {"duplicate-run","duplicate-stop","invalid-time","invalid-fare","overflow","class"})
            QTest::newRow(kind) << QString(kind);
    }
    void reject()
    {
        QFETCH(QString, kind);
        StationGraph graph;
        graph.addStation("original");
        QVector<Train> runs{run()};
        if (kind == "duplicate-run") runs.append(run());
        if (kind == "duplicate-stop") runs[0].stations[1].stationName = "C";
        if (kind == "invalid-time") runs[0].stations[2].arrivalTime = {};
        if (kind == "invalid-fare") runs[0].segmentFares.removeFirst();
        if (kind == "overflow") runs[0].segmentFares[0][SeatClass::Second] = std::numeric_limits<Money>::max();
        auto result = GraphBuilder::build(runs, kind=="class" ? SeatClass(9) : SeatClass::Second, graph);
        QVERIFY(!result.ok());
        if (kind == "duplicate-run") QCOMPARE(result.code, ServiceResult::Code::DuplicateID);
        QVERIFY(graph.station("original"));
        QCOMPARE(graph.stationCount(), 1);
    }
};
QTEST_APPLESS_MAIN(GraphBuilderTest)
#include "test_graphbuilder.moc"
