// 只在临时目录以固定北京时间验证模拟旅客、真实库存和退票触发的队列。
#include "infrastructure/ApplicationController.h"
#include "services/PassengerLookup.h"
#include "TransactionFiles.h"
#include <QtTest>

using namespace rail;
class DecemberTest : public QObject {
    Q_OBJECT
    static QDateTime clock() { return QDateTime::fromString("2026-12-21T22:00:00+08:00", Qt::ISODate); }
    static void refund(ApplicationController &app, const Order &order) {
        RefundResult result;
        auto status = app.refunds().refundOrder({order.orderID, order.phoneNumber, "refund-" + order.orderID}, result);
        QVERIFY2(status.ok(), qPrintable(status.message));
        status = app.processWaitlist();
        QVERIFY2(status.ok(), qPrintable(status.message));
    }
    static void seats(ApplicationController &app, QString run, SeatClass type, int expected, int from = 0) {
        SeatInventoryView view;
        auto s = app.inventory(run, from, 4, type, view);
        QVERIFY2(s.ok(), qPrintable(s.message));
        QCOMPARE(view.availableSeatCount, expected);
    }
private slots:
    void calendarAndInventory() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(), clock);
        app.initializePassengerSchedule();
        QVERIFY2(app.trainStatus().ok(), qPrintable(app.trainStatus().message));
        QCOMPARE(app.trainCount(), 272u);
        QCOMPARE(app.orderCount(), 85u);
        const auto runs = app.trainManager().getAllTrains();
        const auto orders = app.bookings().getBookingHistory();
        for (int day = 15; day <= 31; ++day) {
            const QDate date(2026, 12, day);
            QSet<QString> ids;
            for (const auto &train : runs) if (train.serviceDate == date) ids.insert(train.runID);
            QCOMPARE(ids.size(), 16);
            int groups = 0;
            for (const auto &order : orders) {
                if (!ids.contains(order.legs.first().runID)) continue;
                ++groups;
                QCOMPARE(order.legs.first().seatIDs.size(), order.ticketCount);
                QVERIFY(order.createTime <= clock());
            }
            QCOMPARE(groups, 5);
        }
        QCOMPARE(app.waitlist().getWaitingList().size(), 20);
        for (const auto &wait : app.waitlist().getWaitingList())
            QVERIFY(wait.deadline > clock() && wait.deadline < wait.requestedLegs.first().departureTime);
        QCOMPARE(app.settings().maxWaitMinutes, 120);
        seats(app, "SIM-G701-20261225", SeatClass::Second, 7);
        seats(app, "SIM-G701-20261225", SeatClass::Second, 10, 2);
        seats(app, "SIM-D305-20261225", SeatClass::First, 4);
    }

    void submitAndFulfill() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(), clock);
        app.initializePassengerSchedule();
        const QString id = "SIM-D305-20261225";
        TrainSearchQuery q{"云港东","岚城南", QDate(2026,12,25)};
        QVector<TrainSearchResult> rows;
        QVERIFY(app.search(q, TrainSortMode::DepartureTime, rows).ok());
        QCOMPARE(rows.size(), 2);
        q.mode = TrainSearchMode::Timetable;
        QVERIFY(app.search(q, TrainSortMode::DepartureTime, rows).ok());
        QCOMPARE(rows.size(), 3);
        QCOMPARE(rows.first().runID, id);
        QCOMPARE(rows.first().availableSeatCount, 0);
        BookingRequest r{{{id,0,4,q.serviceDate,{}}},1,{"柳月"},"10000000999","my-wait"};
        WaitOrder w;
        QVERIFY(app.waitlist().createWaitOrder(r, w).ok());
        QCOMPARE(w.deadline, clock().addSecs(7200));
        const PassengerLookup key{"10000000125","林晓"};
        const auto tickets = app.bookings().findBookingsByPhone(key.phone);
        QCOMPARE(tickets.size(), 1);
        QVERIFY(key.matches(tickets.first()));
        refund(app, tickets.first());
        QCOMPARE(app.waitlist().findWaitOrder(w.waitID)->status, WaitStatus::FULFILLED);
        seats(app, id, SeatClass::Second, 9);
        ApplicationController next(dir.path(), clock);
        next.initializePassengerSchedule();
        QVERIFY2(next.trainStatus().ok(), qPrintable(next.trainStatus().message));
        QCOMPARE(next.orderCount(), 86u);
        QCOMPARE(next.bookings().findBooking(tickets.first().orderID)->status, OrderStatus::REFUNDED);
        seats(next, id, SeatClass::Second, 9);
    }

    void queueOrder() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(), clock);
        app.initializePassengerSchedule();
        const QString id = "SIM-G815-20261225";
        seats(app, id, SeatClass::First, 0);
        const auto orders = app.bookings().findBookingsByPhone("10000000225");
        QCOMPARE(orders.size(), 1);
        refund(app, orders.first());
        const auto first = app.waitlist().findByPhone("10000000325");
        const auto second = app.waitlist().findByPhone("10000000425");
        QCOMPARE(first.size(), 1);
        QCOMPARE(second.size(), 1);
        QVERIFY(first.first().sequenceNumber < second.first().sequenceNumber);
        QCOMPARE(first.first().status, WaitStatus::FULFILLED);
        QCOMPARE(second.first().status, WaitStatus::WAITING);
        seats(app, id, SeatClass::First, 1);
        const auto issued = app.bookings().findBooking(first.first().fulfilledOrderID);
        QVERIFY(issued);
        refund(app, *issued);
        QCOMPARE(app.waitlist().findWaitOrder(second.first().waitID)->status, WaitStatus::FULFILLED);
        seats(app, id, SeatClass::First, 2);
    }

    void failedImportCanRetry() {
        QTemporaryDir dir;
        ApplicationController failed(dir.path(), clock, [](const QString &path) {
            return std::make_unique<bookingFixture::FaultFile>(path, "short-write");
        });
        failed.initializePassengerSchedule();
        QVERIFY(!failed.trainStatus().ok());
        QCOMPARE(failed.orderCount(), 0u);
        QVERIFY(!QFile::exists(dir.filePath("state.json")));
        ApplicationController retry(dir.path(), clock);
        retry.initializePassengerSchedule();
        QCOMPARE(retry.trainCount(), 272u);
        QCOMPARE(retry.orderCount(), 85u);
        QCOMPARE(retry.waitlist().getWaitingList().size(), 20);
    }

    void expiryAndDirectoryIsolation() {
        QTemporaryDir dir;
        ApplicationController app(dir.path(), [] { return clock().addDays(-6).addSecs(-43200); });
        app.initializePassengerSchedule();
        QCOMPARE(app.waitlist().getWaitingList().size(), 34);
        ApplicationController next(dir.path(), [] { return clock().addDays(11); });
        next.initializePassengerSchedule();
        QVERIFY2(next.trainStatus().ok(), qPrintable(next.trainStatus().message));
        QCOMPARE(next.orderCount(), 85u);
        QVERIFY(next.waitlist().getWaitingList().isEmpty());
        QCOMPARE(next.waitlist().findByPhone("10000000331").first().status, WaitStatus::EXPIRED);
        QTemporaryDir local;
        ApplicationController normal(local.path(), clock);
        normal.initialize();
        QCOMPARE(normal.trainCount(), 0u);
        QVERIFY(!QFile::exists(local.filePath("state.json")));
    }

    void upgradePreservesOrdersAndEdits() {
        QTemporaryDir dir;
        const auto oldClock = [] { return clock().addDays(-1); };
        ApplicationController old(dir.path(), oldClock);
        old.initializePractice();
        QCOMPARE(old.trainCount(), 112u);
        const QString id = "SIM-D305-20261225";
        BookingRequest r{{{id,0,4,QDate(2026,12,25),{}}},1,{"方雨"},"10000000999","existing"};
        Order original;
        QVERIFY(old.bookings().createBooking(r, original).ok());
        const QString changed = "SIM-G815-20261225";
        auto train = old.trainManager().findTrain(changed).value();
        train.segmentFares.first()[SeatClass::First] += 100;
        AdminRequest edit{AdminAction::Edit, changed, {train}};
        AdminPreview preview;
        QVERIFY(old.admin().preview(edit, preview).ok());
        QVERIFY(old.admin().commit(edit, preview).ok());
        ApplicationController next(dir.path(), clock);
        next.initializePassengerSchedule();
        QVERIFY2(next.trainStatus().ok(), qPrintable(next.trainStatus().message));
        QCOMPARE(next.trainCount(), 272u);
        QCOMPARE(next.orderCount(), 84u);
        QVERIFY(next.bookings().findBooking(original.orderID));
        seats(next, id, SeatClass::Second, 9);
        seats(next, changed, SeatClass::First, 4);
        QCOMPARE(next.trainManager().findTrain(changed)->segmentFares, train.segmentFares);
    }
};
QTEST_GUILESS_MAIN(DecemberTest)
#include "test_december.moc"
