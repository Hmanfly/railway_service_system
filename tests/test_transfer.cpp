// 有界 DFS 的结构、剪枝、不变量和异常输出测试。
#include "TransferFixtures.h"
#include <QSet>
using namespace transferFixture;
class TransferTest : public QObject {
    Q_OBJECT
private slots:
    void through()
    {
        auto m = network({train("1",{"A","B","C","D"},0)});
        auto q = query();
        q.passengerCount = 3;
        q.maxTransfers = 0;
        const auto results = find(m, q);
        QCOMPARE(results.routes.size(), 1);
        const auto &route = results.routes.first();
        QCOMPARE(route.itinerary.legs.size(), 1);
        QCOMPARE(route.itinerary.transferCount, 0);
        QCOMPARE(route.itinerary.totalFare, 300);
        QCOMPARE(route.groupFare, 900);
    }
    void bounds_data()
    {
        QTest::addColumn<int>("maximum");
        QTest::addColumn<int>("count");
        QTest::newRow("no-transfer") << 0 << 0;
        QTest::newRow("one") << 1 << 1;
        QTest::newRow("two") << 2 << 2;
        QTest::newRow("large") << std::numeric_limits<int>::max() << 2;
    }
    void bounds()
    {
        QFETCH(int, maximum);
        QFETCH(int, count);
        auto m = network({train("1",{"A","B"},0),train("2",{"B","C"},50),
                          train("3",{"C","D"},100),train("4",{"B","D"},60)});
        SystemSettings settings;
        settings.maxTransfers = maximum;
        const auto results = find(m, query(), settings);
        QCOMPARE(results.routes.size(), count);
        for (const auto &route : results.routes) {
            QVERIFY(route.itinerary.transferCount <= maximum);
            QCOMPARE(route.itinerary.transferCount, route.itinerary.legs.size()-1);
            QCOMPARE(route.itinerary.totalFare, 100 * route.itinerary.legs.size());
        }
    }
    void backtrack()
    {
        auto m = network({train("1",{"A","B"},0),train("2",{"A","B"},5),train("3",{"B","D"},50)});
        const auto results = find(m);
        QCOMPARE(results.routes.size(), 2);
        QCOMPARE(results.routes[0].trainNumbers,QStringList({"G1","G3"}));
        QCOMPARE(results.routes[1].trainNumbers,QStringList({"G2","G3"}));
    }
    void cutoff()
    {
        auto m = network({train("1",{"A","B"},0),train("2",{"B","D"},50),train("3",{"A","D"},1)});
        SystemSettings settings;
        settings.maxSearchResults = 1;
        auto result = find(m,query(),settings);
        QVERIFY(result.limitReached);
        QCOMPARE(result.routes.size(), 1);
        QCOMPARE(result.matchCount,2);
        QCOMPARE(result.routes.first().trainNumbers,QStringList({"G3"}));
    }
    void loop()
    {
        auto m = network({train("1",{"A","B"},0),train("2",{"B","A"},50),train("3",{"A","D"},100)});
        const auto results = find(m);
        QCOMPARE(results.routes.size(), 1);
        QCOMPARE(results.routes.first().trainNumbers,QStringList({"G3"}));
    }
    void passedStation()
    {
        auto m = network({train("1",{"A","B","C"},0),train("2",{"C","B"},80),train("3",{"B","D"},130)});
        const auto results = find(m);
        QCOMPARE(results.routes.size(), 1);
        QCOMPARE(results.routes.first().trainNumbers,QStringList({"G1","G3"}));
    }
    void sameRunTwice()
    {
        auto t = train("1",{"A","B","C","D"},0,60);
        t.stations[1].departureTime = at(90);
        auto m = network({t, train("2",{"B","C"},80,15)});
        auto result = find(m);
        QCOMPARE(result.routes.size(), 1);
        QCOMPARE(result.routes.first().itinerary.transferCount, 0);
    }
    // 四站全有向无环网络有 6 条候选边、4 条简单路径。独立列出真值表，
    // 穷举所有缺边组合和三种换乘上限，验证反向下界没有误剪或重复收录。
    void exhaustiveSubgraphs()
    {
        const QVector<Train> edges{
            train("1",{"A","B"},0), train("2",{"A","C"},0), train("3",{"A","D"},0),
            train("4",{"B","C"},60), train("5",{"B","D"},60), train("6",{"C","D"},120)};
        for (int bits = 0; bits < 64; ++bits) {
            QVector<Train> subset;
            for (int i = 0; i < edges.size(); ++i)
                if (bits & (1 << i)) subset.append(edges.at(i));
            const auto manager = network(subset);
            for (int transfers = 0; transfers <= 2; ++transfers) {
                auto q = query();
                q.maxTransfers = transfers;
                QSet<QString> expected;
                if (bits & 4) expected.insert("G3");
                if (transfers >= 1 && (bits & 17) == 17) expected.insert("G1/G5");
                if (transfers >= 1 && (bits & 34) == 34) expected.insert("G2/G6");
                if (transfers >= 2 && (bits & 41) == 41) expected.insert("G1/G4/G6");
                const auto results = find(manager, q);
                QCOMPARE(results.routes.size(), expected.size());
                for (const auto &r : results.routes)
                    QVERIFY(expected.remove(r.trainNumbers.join("/")));
                QVERIFY(expected.isEmpty());
            }
        }
    }

    void sameNumberDifferentRun()
    {
        auto t = train("2",{"B","D"},280);
        t.trainNumber = "G1";
        auto m = network({train("1",{"A","B"},200), t});
        const auto result = find(m);
        QCOMPARE(result.routes.size(),1);
        QCOMPARE(result.routes.first().trainNumbers,QStringList({"G1","G1"}));
        QCOMPARE(result.routes.first().itinerary.legs.last().trainRunID,"2");
    }

    void unreachable()
    {
        auto m = network({train("1",{"A","B"},0),train("2",{"C","D"},10)});
        QVERIFY(find(m).routes.isEmpty());
        QVERIFY(find(m,query("missing","D")).routes.isEmpty());
        QVERIFY(find(m,query("A","missing")).routes.isEmpty());
        QVERIFY(find(TrainManager{}).routes.isEmpty());
    }
};
QTEST_APPLESS_MAIN(TransferTest)
#include "test_transfer.moc"
