// 从真实成交文件逐字段制造损坏，验证失败时保留原文及旧内存，下一次启动也不能售票。
#include "BookingFixtures.h"
#include <QTest>

using namespace bookingFixture;

class StateTest : public QObject {
    Q_OBJECT
private slots:
    void damaged_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *kind : {"syntax", "root", "version", "missing", "revision-type", "sequence",
                                 "timestamp", "status", "key", "passenger", "phone", "created", "updated",
                                 "empty-legs", "missing-last", "leg-count", "seat-count", "duplicate-seat",
                                 "missing-seat", "unknown-car", "class", "reverse", "past-end", "wrong-fare",
                                 "negative", "fraction", "amount", "station-gap", "unknown-field", "mode",
                                 "duplicate-id", "duplicate-key", "overlap", "no-offset"})
            QTest::newRow(kind) << QString(kind);
    }

    void damaged()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        Order ticket;
        QVERIFY(app.bookings().createBooking(connection(), ticket).ok());
        const auto before = matrix(app.trainManager());
        const auto broken = corrupt(state(dir), kind);
        QVERIFY(fixture::write(dir, "state.json", broken));
        QCOMPARE(app.reloadTrains().code, Code::InventoryUnavailable);
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(app.bookings().getBookingHistory().size(), 1);
        QVERIFY(!app.bookings().createBooking(request(), ticket).ok());
        ApplicationController other(dir.path(), now);
        other.initialize();
        QCOMPARE(other.trainStatus().code, Code::InventoryUnavailable);
        QCOMPARE(other.trainCount(), 0u);
        QVERIFY(!other.bookings().createBooking(request(), ticket).ok());
        QCOMPARE(fixture::read(dir, "state.json"), broken);
    }

    void multipleLegsRoundTrip()
    {
        QTemporaryDir dir;
        install(dir);
        Order ticket;
        QVector<QStringList> occupied;
        {
            ApplicationController app(dir.path(), now);
            app.initialize();
            QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
            QVERIFY(app.bookings().createBooking(connection(), ticket).ok());
            occupied = matrix(app.trainManager());
        }
        ApplicationController other(dir.path(), now);
        other.initialize();
        QVERIFY2(other.trainStatus().ok(), qPrintable(other.trainStatus().message));
        const auto copy = other.bookings().findBooking(ticket.orderID);
        QVERIFY(copy);
        QCOMPARE(copy->expectedLegCount, 2);
        QCOMPARE(copy->ticketCount, 2);
        QCOMPARE(copy->legs.size(), 2);
        QCOMPARE(copy->totalAmount, 600);
        QCOMPARE(copy->legs[1].seatIDs, ticket.legs[1].seatIDs);
        QCOMPARE(copy->createTime, now());
        QCOMPARE(copy->createTime.offsetFromUtc(), 28800);
        QCOMPARE(copy->updatedAt.time().msec(), 123);
        QCOMPARE(matrix(other.trainManager()), occupied);
        QVERIFY(!fixture::read(dir, "state.json").contains("occupiedByOrderID"));
    }

    void status_data()
    {
        QTest::addColumn<QString>("status");
        for (const char *type : {"ACTIVE", "REFUNDED", "CANCELLED"})
            QTest::newRow(type) << QString(type);
    }

    void status()
    {
        QFETCH(QString, status);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        Order ticket;
        QVERIFY(app.bookings().createBooking(request(), ticket).ok());
        auto root = state(dir);
        auto entry = root["orders"].toArray().first().toObject();
        // 原 v1 夹具只存状态，保留其无凭证退票、可再售的兼容性断言。
        root["schemaVersion"] = 1;
        for (auto field : {"waitOrders", "nextWaitSequence", "pendingInventoryEvents", "processedInventoryEventIDs", "operationLogs"})
            root.remove(field);
        entry.remove("changeHistory");
        entry.remove("refund");
        entry["status"] = status;
        root["orders"] = QJsonArray{entry};
        QVERIFY(replace(dir, root));
        ApplicationController other(dir.path(), now);
        other.initialize();
        QVERIFY(other.trainStatus().ok());
        QCOMPARE(other.bookings().getBookingHistory().size(), 1);
        const auto owner = matrix(other.trainManager()).first().first();
        QCOMPARE(owner, status == "ACTIVE" ? ticket.orderID : QString());
        if (status != "ACTIVE") {
            Order newTicket;
            QVERIFY(other.bookings().createBooking(request("second"), newTicket).ok());
            QCOMPARE(newTicket.legs[0].seatIDs, ticket.legs[0].seatIDs);
            QVERIFY(other.reloadTrains().ok());
            QCOMPARE(other.bookings().getBookingHistory({}, OrderStatus::ACTIVE).size(), 1);
        }
    }

    void backup_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"missing-main", "corrupt-main", "missing-and-invalid-backup"})
            QTest::newRow(name) << QString(name);
    }

    void backup()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        Order ticket;
        QVERIFY(app.bookings().createBooking(request(), ticket).ok());
        auto first = fixture::read(dir, "state.json");
        QVERIFY(app.bookings().createBooking(request("two"), ticket).ok());
        if (kind == "corrupt-main")
            QVERIFY(fixture::write(dir, "state.json", "{"));
        else
            QVERIFY(QFile::remove(dir.filePath("state.json")));
        if (kind == "missing-and-invalid-backup")
            QVERIFY(fixture::write(dir, "backup/state.json", "[]"));
        QVERIFY(!app.reloadTrains().ok());
        QCOMPARE(app.revision(), 2);
        ApplicationController restart(dir.path(), now);
        restart.initialize();
        QVERIFY(restart.trainStatus().message.contains("备份"));
        if (kind == "missing-main") {
            QVERIFY(restart.trainStatus().ok());
            QCOMPARE(fixture::read(dir, "state.json"), first);
            QCOMPARE(restart.revision(), 1);
            QCOMPARE(restart.bookings().getBookingHistory().size(), 1);
        } else {
            QVERIFY(!restart.trainStatus().ok());
            if (kind == "corrupt-main") {
                QVERIFY(restart.trainStatus().message.contains("通过校验"));
                QCOMPARE(fixture::read(dir, "state.json"), QByteArray("{"));
                QCOMPARE(fixture::read(dir, "backup/state.json"), first);
            } else {
                QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
            }
        }
    }

private:
    static QByteArray corrupt(QJsonObject root, const QString &kind)
    {
        if (kind == "syntax") return "{";
        if (kind == "root") return "[]";
        auto order = root["orders"].toArray().first().toObject();
        auto legs = order["legs"].toArray();
        auto last = legs.last().toObject();
        if (kind == "version") root["schemaVersion"] = 5;
        if (kind == "missing") root.remove("updatedAt");
        if (kind == "revision-type") root["revision"] = "1";
        if (kind == "sequence") root["nextOrderSequence"] = 1;
        if (kind == "timestamp") root["updatedAt"] = false;
        if (kind == "mode") root["mode"] = "demo";
        if (kind == "unknown-field") order["future"] = true;
        if (kind == "status") order["status"] = "WAITING";
        if (kind == "key") order.remove("idempotencyKey");
        if (kind == "passenger") order["passengerNames"] = QJsonArray{"甲"};
        if (kind == "phone") order["phoneNumber"] = 123;
        if (kind == "created") order["createTime"] = QJsonValue::Null;
        if (kind == "updated") order["updatedAt"] = "2000-01-01T00:00:00Z";
        if (kind == "no-offset") order["createTime"] = "2026-12-18T10:11:12";
        if (kind == "leg-count") order["expectedLegCount"] = 3;
        if (kind == "seat-count") last["seatIDs"] = QJsonArray{"solo"};
        if (kind == "duplicate-seat") last["seatIDs"] = QJsonArray{"solo","solo"};
        if (kind == "missing-seat") last["seatIDs"] = QJsonArray{"solo","unknown"};
        if (kind == "unknown-car") last["runID"] = "unknown";
        if (kind == "class") last["seatClass"] = "business";
        if (kind == "reverse") last["toIndex"] = 1;
        if (kind == "past-end") last["toIndex"] = 4;
        if (kind == "wrong-fare") last["farePerTicket"] = 200;
        if (kind == "negative") last["farePerTicket"] = -1;
        if (kind == "fraction") last["farePerTicket"] = 100.5;
        if (kind == "amount") order["totalAmount"] = 0;
        if (kind == "station-gap") last["fromIndex"] = 1;
        legs[1] = last;
        if (kind == "empty-legs") legs = {};
        // 即使剩下的行程、人数、总价仍然自洽，独立保存的段数也会发现整个末段缺失。
        if (kind == "missing-last") {
            legs.removeLast();
            order["totalAmount"] = 400;
        }
        order["legs"] = legs;
        root["orders"] = QJsonArray{order};
        if (kind.startsWith("duplicate-") || kind == "overlap") {
            auto second = order;
            if (kind != "duplicate-id") second["orderID"] = "other";
            if (kind != "duplicate-key") second["idempotencyKey"] = "another";
            if (kind != "overlap") second["status"] = "CANCELLED";
            root["orders"] = QJsonArray{order, second};
            root["nextOrderSequence"] = 3;
        }
        return QJsonDocument(root).toJson();
    }
};
QTEST_GUILESS_MAIN(StateTest)
#include "test_state.moc"
