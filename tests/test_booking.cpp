// 在临时车次和可控时钟上验证服务的参数、偏好、票价、幂等性和多段提交。
#include "BookingFixtures.h"
#include <QTest>
#include <limits>

using namespace bookingFixture;

class BookingTest : public QObject {
    Q_OBJECT
private slots:
    void validate_data()
    {
        QTest::addColumn<BookingRequest>("input");
        QTest::addColumn<int>("expected");
        auto row = [](const char *name, const BookingRequest &r, Code code) {
            QTest::newRow(name) << r << static_cast<int>(code);
        };
        auto r = request();
        row("direct", r, Code::Success);
        row("no-passengers", request("zero", 0), Code::InvalidData);
        row("too-many", request("large", 100), Code::InvalidData);
        row("not-enough", request("seven", 7), Code::InsufficientSeats);
        row("blank-key", request("  "), Code::InvalidID);
        r.phoneNumber = "133";
        row("phone", r, Code::InvalidData);
        r = request();
        r.passengerNames[0] = " ";
        row("empty-name", r, Code::InvalidData);
        r = request();
        r.passengerNames.clear();
        row("missing-person", r, Code::InvalidData);
        r = request();
        auto &leg = r.legs.first();
        leg.runID = "no";
        row("missing-train", r, Code::NotFound);
        r = request();
        r.legs[0].fromIndex = -1;
        row("from", r, Code::InvalidInterval);
        r = request();
        r.legs[0].toIndex = 4;
        row("to", r, Code::InvalidInterval);
        r.legs[0].toIndex = 0;
        row("same", r, Code::InvalidInterval);
        r.legs[0].fromIndex = 1;
        row("reverse", r, Code::InvalidInterval);
        r = request();
        r.legs[0].boardingDate = QDate(2026, 12, 21);
        row("wrong-day", r, Code::InvalidQuery);
        r = request();
        r.legs[0].preference.seatClass = static_cast<SeatClass>(99);
        row("unknown-class", r, Code::NotFound);
        r = request();
        r.legs[0].preference.preferredCarriage = 88;
        row("strict-car", r, Code::InsufficientSeats);
        r = connection();
        r.legs[1].fromIndex = 1;
        r.legs[1].boardingDate = QDate(2026, 12, 20);
        row("disconnected", r, Code::InvalidData);
        r.legs.clear();
        row("empty-itinerary", r, Code::InvalidQuery);
    }

    void validate()
    {
        QFETCH(BookingRequest, input);
        QFETCH(int, expected);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto service = app.bookings();
        const auto before = matrix(app.trainManager());
        QCOMPARE(int(service.validateBookingRequest(input).code), expected);
        QCOMPARE(matrix(app.trainManager()), before);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
        if (expected != int(Code::Success)) {
            Order result;
            QCOMPARE(int(service.createBooking(input, result).code), expected);
            QVERIFY(result.orderID.isEmpty());
            QVERIFY(service.getBookingHistory().isEmpty());
            QCOMPARE(matrix(app.trainManager()), before);
            QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
        }
    }

    void confirmNeighborsAcrossMidnight()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto input = request("two", 2);
        BookingPreview plan;
        QVERIFY(app.bookings().previewBooking(input, plan).ok());
        QCOMPARE(plan.totalAmount, 600);
        QCOMPARE(plan.legs.first().seatIDs, QStringList({"ocean", "stone"}));
        QVERIFY(plan.explanations.first().contains("邻座"));
        QCOMPARE(app.revision(), 0);
        Order ticket;
        auto done = app.bookings().createBooking(input, ticket, &plan);
        QVERIFY2(done.ok(), qPrintable(done.message));
        QCOMPARE(app.revision(), 1);
        QCOMPARE(ticket.legs[0].farePerTicket, 300);
        QCOMPARE(ticket.totalAmount, 600);
        QCOMPARE(ticket.passengerNames, input.passengerNames);
        QCOMPARE(ticket.legs[0].seatIDs, plan.legs[0].seatIDs);
        auto view = app.bookings().describe(ticket.legs[0]);
        QCOMPARE(view.from.departureTime.date().daysTo(view.to.arrivalTime.date()), 1);
        QCOMPARE(view.seats[1].position, SeatPosition::Middle);
        QCOMPARE(matrix(app.trainManager())[3], QStringList({ticket.orderID, ticket.orderID, ticket.orderID}));
    }

    void fallbackNeverChangesClass()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto input = request();
        auto &pref = input.legs[0].preference;
        pref.seatClass = SeatClass::First;
        pref.preferredCarriage = 999;
        pref.allowFallback = true;
        Order ticket;
        QVERIFY(app.bookings().createBooking(input, ticket).ok());
        QCOMPARE(ticket.totalAmount, 600);
        QCOMPARE(ticket.legs.first().seatIDs, QStringList{"first"});
    }

    void cutoff_data()
    {
        QTest::addColumn<int>("offset");
        QTest::newRow("one-ms-before") << -1;
        QTest::newRow("exact") << 0;
        QTest::newRow("past") << 1;
    }

    void cutoff()
    {
        QFETCH(int, offset);
        QTemporaryDir dir;
        install(dir);
        const auto time = inventoryFixture::run().stations.first().departureTime.addSecs(-1800);
        ApplicationController app(dir.path(), [=]{ return time.addMSecs(offset).toUTC(); });
        app.initialize();
        Order ticket;
        QCOMPARE(app.bookings().createBooking(request(), ticket).code,
                 offset < 0 ? Code::Success : Code::CutoffPassed);
    }

    void duplicateAfterRestartAndHistory()
    {
        QTemporaryDir dir;
        install(dir);
        Order first, second;
        {
            ApplicationController app(dir.path(), now);
            app.initialize();
            QVERIFY(app.bookings().createBooking(request(), first).ok());
            QCOMPARE(app.bookings().createBooking(request(), second).code, Code::DuplicateRequest);
        }
        ApplicationController app(dir.path(), [] { return now().addSecs(2); });
        app.initialize();
        const auto before = fixture::read(dir, "state.json");
        QCOMPARE(app.bookings().createBooking(request(), second).code, Code::DuplicateRequest);
        QCOMPARE(fixture::read(dir, "state.json"), before);
        QVERIFY(app.bookings().createBooking(request("next"), second).ok());
        QVERIFY(first.orderID != second.orderID);
        QVERIFY(second.orderID.contains("00000002"));
        QCOMPARE(app.bookings().getBookingHistory().first().orderID, second.orderID);
        QCOMPARE(app.bookings().getBookingHistory({}, {}, false).first().orderID, first.orderID);
        QCOMPARE(app.bookings().findBookingsByPhone(first.phoneNumber).size(), 2);
        QCOMPARE(app.bookings().findBooking(first.orderID)->totalAmount, 300);
        QVERIFY(!app.bookings().findBooking("absent"));
        QCOMPARE(state(dir)["nextOrderSequence"].toInteger(), 3);
        QCOMPARE(fixture::read(dir, "backup/state.json"), before);
    }

    void overflowDoesNotCreateAnOrder()
    {
        QTemporaryDir dir;
        auto train = inventoryFixture::run();
        train.segmentFares[0][SeatClass::Second] = std::numeric_limits<Money>::max() - 200;
        QVERIFY(JsonDataStore(dir.path()).saveTrains({train}).ok());
        ApplicationController app(dir.path(), now);
        app.initialize();
        Order ticket;
        QVERIFY(!app.bookings().createBooking(request("two", 2), ticket).ok());
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
        QVERIFY(app.bookings().createBooking(request(), ticket).ok());
        QCOMPARE(state(dir)["orders"].toArray().first().toObject()["totalAmount"].toInteger(),
                 std::numeric_limits<Money>::max());
        QVERIFY(app.reloadTrains().ok());
    }
};

QTEST_GUILESS_MAIN(BookingTest)
#include "test_booking.moc"
