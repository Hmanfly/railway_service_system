// 独立验证时间边界及实体的值语义，测试输入不进入应用。
#include "models/ItineraryResult.h"
#include "models/Order.h"
#include "models/Train.h"
#include "models/WaitOrder.h"

#include <QTest>

using namespace rail;

class ModelTest : public QObject {
    Q_OBJECT

private slots:
    void durationUsesCalendarDates()
    {
        GraphEdge leg;
        QVERIFY(!leg.durationSeconds());
        leg.departureTime = QDateTime::fromString("2026-01-01T23:50:00+08:00", Qt::ISODate);
        leg.arrivalTime = leg.departureTime.addSecs(30 * 60);
        QCOMPARE(leg.arrivalTime.date(), QDate(2026, 1, 2));
        QCOMPARE(leg.durationSeconds().value_or(-1), 1800);
        leg.arrivalTime = leg.arrivalTime.addDays(1);
        QCOMPARE(leg.durationSeconds().value_or(-1), 88200);
        leg.arrivalTime = leg.departureTime;
        QVERIFY(!leg.durationSeconds());
        leg.arrivalTime = leg.departureTime.addSecs(-60);
        QVERIFY(!leg.durationSeconds());
    }

    void trainCopiesKeepSeparateIntervals()
    {
        Train first;
        first.stations.resize(4);
        first.seats.resize(1);
        first.seats.first().occupiedByOrderID.resize(first.stations.size() - 1);
        Train second = first;
        second.seats.first().occupiedByOrderID[1] = "order";
        QCOMPARE(first.seats.first().occupiedByOrderID, QVector<QString>(3));
        QCOMPARE(second.seats.first().occupiedByOrderID, QVector<QString>({"", "order", ""}));
    }

    void historyRetainsOldSeats()
    {
        Order order;
        order.legs = {{"run-A", 0, 2, {"01A"}, 12345}, {"run-B", 2, 3, {"02F"}, 6789}};
        ChangeRecord snapshot;
        snapshot.previousLegs = order.legs;
        order.changeHistory.append(snapshot);
        order.legs[1].seatIDs[0] = "03D";
        QCOMPARE(order.changeHistory.first().previousLegs[1].seatIDs.first(), QString("02F"));
        QCOMPARE(order.legs[0].farePerTicket + order.legs[1].farePerTicket, 19134);
    }

    void waitRequestRetainsSelectedRoute()
    {
        ItineraryResult result;
        result.legs.resize(2);
        result.legs.last().trainRunID = "run-B";
        WaitOrder request;
        request.requestedLegs = result.legs;
        result.legs.clear();
        QCOMPARE(request.requestedLegs.size(), 2);
        QCOMPARE(request.requestedLegs.last().trainRunID, QString("run-B"));
        QCOMPARE(request.status, WaitStatus::WAITING);
        QVERIFY(request.fulfilledOrderID.isEmpty());
        QVERIFY(!request.seatPreference.preferredCarriage);
        QVERIFY(!request.seatPreference.seatPosition);
        QVERIFY(!request.seatPreference.allowFallback);
    }
};

QTEST_APPLESS_MAIN(ModelTest)
#include "test_models.moc"
