// 先发现的路线故意更慢、更贵、换乘更多，检验 DFS 末尾的优解不会被显示条数排除。
#include "TransferFixtures.h"
using namespace transferFixture;
class TransferTopKTest : public QObject {
    Q_OBJECT
private slots:
    void shortageAndClock()
    {
        auto m = network({train("1",{"A","B"},0),train("2",{"B","D"},60)});
        auto q = query();
        q.seatClass = SeatClass::First;
        const SeatAllocationPlan plan{"2",0,1,SeatClass::First,1,{"first"},true,{}};
        QVERIFY(SeatAllocator::reserveSeats(m,{plan},"full").ok());
        QVERIFY(find(m,q).routes.isEmpty());
        q.mode = TransferMode::IncludeWaitlist;
        auto r = find(m,q);
        QCOMPARE(r.routes.size(),1);
        const auto &route = r.routes.first();
        QCOMPARE(route.status,RouteStatus::WAITLIST_REQUIRED);
        QCOMPARE(route.legStatus,QVector<RouteStatus>({RouteStatus::AVAILABLE, RouteStatus::WAITLIST_REQUIRED}));
        QCOMPARE(route.itinerary.availableSeatsByLeg,QVector<int>({1,0}));
        QCOMPARE(route.waitDeadline,clockNow().addSecs(7200));
        TransferSnapshot snapshot{m.getAllTrains(),{},at(-30)};
        QVERIFY(TransferSearchService::searchSnapshot(snapshot,q,r).ok());
        QVERIFY(r.routes.isEmpty());
        snapshot.now = at(1);
        QVERIFY(TransferSearchService::searchSnapshot(snapshot,q,r).ok());
        QVERIFY(r.routes.isEmpty());
        q.passengerCount = 2;
        QVERIFY(find(m,q).routes.isEmpty());
    }
    void missingClass()
    {
        auto t = train("1",{"A","D"},0);
        t.seats.removeLast();
        auto q = query();
        q.seatClass = SeatClass::Business;
        q.mode = TransferMode::IncludeWaitlist;
        QVERIFY(find(network({t}),q).routes.isEmpty());
    }
    void frozenSnapshot()
    {
        auto m = network({train("1",{"A","D"},0)});
        auto q = query();
        q.seatClass = SeatClass::First;
        TransferSnapshot snapshot{m.getAllTrains(),{},clockNow()};
        QVERIFY(SeatAllocator::reserveSeats(m,{{"1",0,1,SeatClass::First,1,{"first"},true,{}}},"x").ok());
        TransferSearchResults r;
        QVERIFY(TransferSearchService::searchSnapshot(snapshot,q,r).ok());
        QCOMPARE(r.routes.first().status,RouteStatus::AVAILABLE);
        QVERIFY(find(m,q).routes.isEmpty());
    }
    void budgets()
    {
        auto m = network({train("1",{"A","D"},0),train("2",{"A","D"},15)});
        auto q = query();
        q.budget.maxExpandedStates = 1;
        auto r = find(m,q);
        QCOMPARE(r.completion, SearchCompletion::TRUNCATED);
        QCOMPARE(r.expandedStates,1);
        QCOMPARE(r.routes.size(),1);
        q.budget.maxExpandedStates = 2;
        QCOMPARE(find(m,q).completion, SearchCompletion::COMPLETE);
        q.budget.searchTimeoutMs = 0;
        QCOMPARE(find(m,q).completion, SearchCompletion::TRUNCATED);
        q.budget.cancelled = std::make_shared<std::atomic_bool>(true);
        r = find(m,q);
        QCOMPARE(r.completion, SearchCompletion::CANCELLED);
        QVERIFY(r.routes.isEmpty());
    }
    void journey()
    {
        auto m = network({train("1",{"A","B"},0),train("2",{"B","D"},90)});
        auto q = query();
        q.budget.maxJourneyMinutes = 119;
        QVERIFY(find(m,q).routes.isEmpty());
        q.budget.maxJourneyMinutes = 120;
        QCOMPARE(find(m,q).routes.size(),1);
    }
    void lastIsBest_data()
    {
        QTest::addColumn<TransferSortMode>("mode");
        QTest::newRow("arrival") << TransferSortMode::Arrival;
        QTest::newRow("duration") << TransferSortMode::Duration;
        QTest::newRow("fare") << TransferSortMode::Fare;
        QTest::newRow("changes") << TransferSortMode::Transfers;
    }
    void lastIsBest()
    {
        QFETCH(TransferSortMode,mode);
        auto m = network({train("1",{"A","B"},0),train("2",{"A","B"},0),train("3",{"A","B"},0),
                          train("4",{"B","D"},60),train("5",{"A","D"},0,10,20)});
        SystemSettings settings;
        settings.maxSearchResults = 3;
        TransferSearchResults output;
        QVERIFY(TransferSearchService(m,settings,clockNow).search(query(),output,mode).ok());
        QCOMPARE(output.completion, SearchCompletion::COMPLETE);
        QCOMPARE(output.matchCount,4);
        QVERIFY(output.limitReached);
        QStringList first;
        for (const auto &route : output.routes) first << route.trainNumbers.first();
        QCOMPARE(first,QStringList({"G5","G1","G2"}));
    }
};
QTEST_APPLESS_MAIN(TransferTopKTest)
#include "test_transfer_topk.moc"
