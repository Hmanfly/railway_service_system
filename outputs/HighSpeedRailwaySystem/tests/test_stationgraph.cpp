// 内存图验证平行边、方向、站点去重和反向下界。
#include "structures/StationGraph.h"
#include <QTest>
using namespace rail;
namespace {
TrainEdge edge(QString from, QString to, QString id = "r1")
{
    const auto start = QDateTime::fromString("2026-12-20T08:00:00+08:00", Qt::ISODate);
    return {{id, from, to, 0, 1, start, start.addSecs(600), 300}, "G8", SeatClass::Second, 0};
}
}
class StationGraphTest : public QObject {
    Q_OBJECT
private slots:
    void empty()
    {
        StationGraph graph;
        QCOMPARE(graph.edgeCount(), 0);
        QCOMPARE(graph.stationCount(), 0);
        QVERIFY(!graph.station("A"));
        QVERIFY(graph.minimumLegsTo("A").isEmpty());
    }
    void stations()
    {
        StationGraph graph;
        QVERIFY(!graph.addStation(""));
        QVERIFY(graph.addStation("青屿"));
        QVERIFY(!graph.addStation("青屿"));
        QCOMPARE(graph.stationCount(), 1);
        QCOMPARE(graph.station("青屿")->name, "青屿");
    }
    void missing()
    {
        StationGraph graph;
        graph.addStation("A");
        QVERIFY(!graph.addEdge(edge("A","B")).ok());
        QVERIFY(!graph.addEdge(edge("A","A")).ok());
        QVERIFY(graph.station("A")->outgoing.empty());
        QCOMPARE(graph.stationCount(), 1);
    }
    void directedParallel()
    {
        StationGraph graph;
        graph.addStation("A");
        graph.addStation("B");
        QVERIFY(graph.addEdge(edge("A","B")).ok());
        QVERIFY(graph.addEdge(edge("A","B","r2")).ok());
        QVERIFY(!graph.addStation("A"));
        QStringList ids;
        graph.station("A")->outgoing.forEach([&](const TrainEdge &e) { ids.append(e.leg.trainRunID); });
        QCOMPARE(ids, QStringList({"r1","r2"}));
        QCOMPARE(graph.edgeCount(), 2);
        QVERIFY(graph.station("B")->outgoing.empty());
        QCOMPARE(graph.station("B")->predecessors.size(), 2u);
    }
    void lowerBound()
    {
        StationGraph graph;
        for (const auto *name : {"A","B","C","D","E"}) graph.addStation(name);
        for (const auto &part : {edge("A","B"),edge("B","A"),edge("B","C"),edge("C","D"),edge("B","D")})
            QVERIFY(graph.addEdge(part).ok());
        auto distance = graph.minimumLegsTo("D");
        QCOMPARE(distance.value("D"), 0);
        QCOMPARE(distance.value("A"), 2);
        QCOMPARE(distance.value("B"), 1);
        QVERIFY(!distance.contains("E"));
    }
    void growth()
    {
        StationGraph graph;
        graph.addStation("A");
        const auto *first = graph.station("A");
        for (int i=0; i<500; ++i) {
            auto name = QString::number(i);
            graph.addStation(name);
            QVERIFY(graph.addEdge(edge("A",name)).ok());
        }
        QCOMPARE(graph.station("A"), first);
        QCOMPARE(first->outgoing.size(), 500u);
    }
};
QTEST_APPLESS_MAIN(StationGraphTest)
#include "test_stationgraph.moc"
