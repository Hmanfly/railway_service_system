// 整单校验、幂等、取消和跨版本严格读取。
#include "WaitFixtures.h"
#include <QTest>
using namespace waitFixture;
class WaitlistTest : public QObject {
    Q_OBJECT
private slots:
    void validation_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"available","missing","date","people","phone","names","class","position",
                                 "connection","last-leg","empty","reversed","cutoff","duplicate"})
            QTest::newRow(name) << QString(name);
    }

    void validation()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        auto time = now();
        ApplicationController app(dir.path(), [&]{ return time; });
        app.initialize();
        buy(app, request("all", 6));
        auto r = request("join");
        if (kind == "available") r.legs[0].runID = "next";
        if (kind == "missing") r.legs[0].runID = "absent";
        if (kind == "date") r.legs[0].boardingDate = QDate();
        if (kind == "people") r = request("large", 100);
        if (kind == "phone") r.phoneNumber = "000";
        if (kind == "names") r.passengerNames = {};
        if (kind == "class") r.legs[0].preference.seatClass = SeatClass(5);
        if (kind == "position") r.legs[0].preference.seatPosition = SeatPosition(-1);
        if (kind == "connection") { r = connection(); r.legs[0].toIndex = 1; }
        if (kind == "last-leg") { r = connection(); r.legs[1].toIndex = 7; }
        if (kind == "empty") r.legs.clear();
        if (kind == "reversed") r.legs[0].toIndex = 0;
        if (kind == "cutoff") time = inventoryFixture::run().stations[0].departureTime.addSecs(-1800);
        if (kind == "duplicate") r.idempotencyKey = "all";
        const auto bytes = fixture::read(dir, "state.json");
        WaitOrder output;
        QVERIFY(!app.waitlist().validateWaitRequest(r).ok());
        QVERIFY(!app.waitlist().createWaitOrder(r, output).ok());
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        QVERIFY(app.waitlist().getWaitingList().isEmpty());
    }

    void quoteCancelAndReplay()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        buy(app, request("all", 6));
        const auto before = matrix(app.trainManager());
        WaitOrder shown, w;
        const auto r = request("new", 3);
        QVERIFY(app.waitlist().previewWaitOrder(r, shown).ok());
        QCOMPARE(shown.requestedLegs.first().fare, 300);
        QCOMPARE(app.revision(), 1);
        ++shown.requestedLegs[0].fare;
        QCOMPARE(app.waitlist().createWaitOrder(r, w, &shown).code, Code::StaleState);
        w = join(app, r);
        QCOMPARE(w.sequenceNumber, 1);
        QCOMPARE(app.waitlist().createWaitOrder(r, shown).code, Code::DuplicateRequest);
        QVERIFY(!app.waitlist().cancelWaitOrder(w.waitID, "13011112222").ok());
        QVERIFY(app.waitlist().cancelWaitOrder(w.waitID, w.phoneNumber).ok());
        QVERIFY(!app.waitlist().cancelWaitOrder(w.waitID, w.phoneNumber).ok());
        QCOMPARE(app.waitlist().findByPhone(w.phoneNumber).first().status, WaitStatus::CANCELLED);
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(app.logs(OperationType::Cancelled).size(), 1);
        QCOMPARE(join(app, request("again")).sequenceNumber, 2);
    }

    void invalidState_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"id","sequence","status","missing","count","names","class","fare","deadline",
                             "link","orphan","processed","event","event-type","released","extra","log","v4","counter"})
            QTest::newRow(name) << QString(name);
    }

    void invalidState()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        pending(app);
        if (kind == "processed" || kind == "orphan") QVERIFY(app.processWaitlist().ok());
        auto root = state(dir);
        auto item = root["waitOrders"].toArray().first().toObject();
        auto leg = item["legs"].toArray().first().toObject();
        if (kind == "status") item["status"] = "SUCCESS";
        if (kind == "count") item["expectedLegCount"] = 2;
        if (kind == "names") item["ticketCount"] = 1;
        if (kind == "class") leg["seatClass"] = "unknown";
        if (kind == "extra") leg["seatIDs"] = QJsonArray{"solo"};
        if (kind == "fare") leg["farePerTicket"] = 0;
        if (kind == "deadline") item["deadlineAt"] = item.value("createTime");
        if (kind == "link") item["fulfilledOrderID"] = "orphan";
        if (kind == "orphan") item["fulfilledOrderID"] = "missing";
        if (kind == "counter") root["nextWaitSequence"] = 1;
        item["legs"] = kind == "missing" ? QJsonArray{} : QJsonArray{leg};
        QJsonArray waits{item};
        if (kind == "id" || kind == "sequence") {
            if (kind == "sequence") item["waitOrderID"] = "new";
            else item["sequenceNumber"] = 2;
            item["idempotencyKey"] = "other";
            waits.append(item);
            root["nextWaitSequence"] = 3;
        }
        root["waitOrders"] = waits;
        if (kind == "processed") {
            auto ids = root["processedInventoryEventIDs"].toArray();
            ids.append(ids.first().toString());
            root["processedInventoryEventIDs"] = ids;
        }
        if (kind.startsWith("event") || kind == "released") {
            auto event = root["pendingInventoryEvents"].toArray().first().toObject();
            if (kind == "event") event["revision"] = "3";
            if (kind == "event-type") event["eventType"] = "invalid";
            if (kind == "released") event["intervals"] = QJsonArray{};
            root["pendingInventoryEvents"] = QJsonArray{event};
        }
        if (kind == "log") root["operationLogs"] = QJsonArray{42};
        if (kind == "v4") root["schemaVersion"] = 5;
        QVERIFY(replace(dir, root));
        const auto bytes = fixture::read(dir, "state.json");
        ApplicationController restarted(dir.path(), now);
        restarted.initialize();
        QVERIFY(!restarted.trainStatus().ok());
        QVERIFY(!restarted.waitlist().availability().ok());
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
    }

    void reservedKey()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        buy(app, request("all", 6));
        const auto w = join(app);
        auto another = request("fulfill-" + w.waitID);
        another.legs[0].runID = "next";
        Order out;
        QCOMPARE(app.bookings().createBooking(another, out).code, Code::DuplicateRequest);
        QCOMPARE(app.waitlist().validateWaitRequest(another).code, Code::DuplicateRequest);
    }

    void upgradeV2()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto order = buy(app);
        const auto refund = release(app, order);
        auto root = state(dir);
        stripActivity(root);
        QVERIFY(replace(dir, root));
        const auto original = fixture::read(dir, "state.json");
        ApplicationController other(dir.path(), now);
        other.initialize();
        QVERIFY(other.trainStatus().ok());
        QVERIFY(other.logs().isEmpty());
        QCOMPARE(other.pendingCount(), 0);
        QVERIFY(other.waitlist().history().isEmpty());
        buy(other, request("next"));
        QCOMPARE(fixture::read(dir, "backup/state.json"), original);
        QCOMPARE(state(dir)["schemaVersion"].toInt(), 4);
        const auto saved = other.bookings().findBooking(order.orderID).value();
        QCOMPARE(saved.refund->refundID, refund.record.refundID);
        QCOMPARE(saved.idempotencyKey, order.idempotencyKey);
    }
};
QTEST_GUILESS_MAIN(WaitlistTest)
#include "test_waitlist.moc"
