// 故障注入和双进程验收。父进程持有临时目录，子进程创建交易、重启回读或持有目录锁。
#include "BookingFixtures.h"
#include "TransactionFiles.h"
#include "services/BookingTransactionService.h"
#include <QTest>
#include <QLockFile>
#include <QProcess>
#include <iostream>
#include <cstdlib>
#include <limits>

using namespace bookingFixture;

namespace {
int child(const QString &path, const QString &action)
{
    if (action == "hold") {
        QLockFile lock(StateDataStore(path).lockPath());
        if (!lock.tryLock())
            return 2;
        std::cout << "locked" << std::endl;
        std::cin.get();
        return 0;
    }
    if (action == "stop-after-commit") {
        ApplicationController writer(path, now, [](const QString &file) {
            return std::make_unique<StopAfterCommit>(file);
        });
        writer.initialize();
        Order result;
        (void)writer.bookings().createBooking(connection(), result);
        return 6;
    }
    ApplicationController app(path, now);
    app.initialize();
    if (!app.trainStatus().ok())
        return 3;
    if (action == "create") {
        Order result;
        if (!app.bookings().createBooking(connection(), result).ok()
            || !app.bookings().createBooking(request(), result).ok())
            return 4;
    }
    const auto orders = app.bookings().getBookingHistory();
    QVector<TrainSearchResult> rows;
    if (orders.size() != 2 || !app.search(app.suggestedQuery(), TrainSortMode::DepartureTime, rows).ok())
        return 5;
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out << app.revision() << matrix(app.trainManager());
    for (const auto &row : rows)
        out << row.runID << row.availableSeatCount;
    for (const auto &order : orders) {
        out << order.orderID << order.phoneNumber << order.passengerNames << order.totalAmount
            << order.expectedLegCount << order.createTime << order.updatedAt << order.idempotencyKey;
        for (const auto &leg : order.legs)
            out << leg.runID << leg.fromIndex << leg.toIndex << leg.seatIDs << leg.farePerTicket;
    }
    std::cout << bytes.toBase64().constData() << std::endl;
    return 0;
}
} // namespace

class TransactionTest : public QObject {
    Q_OBJECT
private slots:
    void storageFailure_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"short-write", "disk-error", "commit-error", "backup-path", "first-write"})
            QTest::newRow(name) << QString(name);
    }

    void storageFailure()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        bool inject = kind == "first-write";
        ApplicationController app(dir.path(), now, [&](const QString &path) -> std::unique_ptr<QSaveFile> {
            if (inject)
                return std::make_unique<FaultFile>(path, kind);
            return std::make_unique<QSaveFile>(path);
        });
        app.initialize();
        Order result;
        if (!inject)
            QVERIFY(app.bookings().createBooking(request(), result).ok());
        if (kind == "backup-path")
            QVERIFY(fixture::write(dir, "backup", "locked"));
        inject = true;
        const auto id = result.orderID;
        const auto before = matrix(app.trainManager());
        const auto bytes = fixture::read(dir, "state.json");
        const auto revision = app.revision();
        const auto failure = app.bookings().createBooking(connection(), result);
        QCOMPARE(failure.code, Code::WriteError);
        QCOMPARE(result.orderID, id);
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(app.revision(), revision);
        QCOMPARE(app.bookings().getBookingHistory().size(), revision);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        if (kind == "first-write")
            QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
        if (kind != "backup-path") {
            inject = false;
            QVERIFY(app.bookings().createBooking(connection(), result).ok());
            QCOMPARE(app.revision(), revision + 1);
        }
    }

    void staleOffer_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"seat", "fare", "revision", "train-file", "out-of-band-inventory"})
            QTest::newRow(name) << QString(name);
    }

    void staleOffer()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto input = request("pair", 2);
        BookingPreview shown;
        QVERIFY(app.bookings().previewBooking(input, shown).ok());
        if (kind == "seat") shown.legs[0].seatIDs[1] = "leaf";
        if (kind == "fare") ++shown.totalAmount;
        if (kind == "revision") ++shown.revision;
        if (kind == "train-file")
            QVERIFY(fixture::write(dir, "trains.json", fixture::read(dir, "trains.json") + " "));
        if (kind == "out-of-band-inventory")
            QVERIFY(SeatAllocator::reserveSeats(app.trainManager(), {inventoryFixture::plan(0, 1, {"stone"})}, "other").ok());
        const auto before = matrix(app.trainManager());
        Order ticket;
        QCOMPARE(app.bookings().createBooking(input, ticket, &shown).code, Code::StaleState);
        QVERIFY(app.bookings().getBookingHistory().isEmpty());
        QCOMPARE(matrix(app.trainManager()), before);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
    }

    void candidateFailure_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"builder", "duplicate-manager-id", "partial-seat-conflict", "amount", "missing-last"})
            QTest::newRow(name) << QString(name);
    }

    void candidateFailure()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        Order original;
        QVERIFY(app.bookings().createBooking(request(), original).ok());
        BookingState live;
        StateDataStore store(dir.path());
        BookingTransactionService transaction(live, store);
        QVERIFY(transaction.restore().ok());
        const auto before = matrix(live.trains);
        const auto bytes = fixture::read(dir, "state.json");
        Order result;
        auto status = transaction.append([&](const BookingState &, Order &order) -> ServiceResult {
            if (kind == "builder")
                return {Code::InvalidData, "候选订单生成失败"};
            order = original;
            order.idempotencyKey = "other";
            if (kind != "duplicate-manager-id") order.orderID = "other";
            order.legs[0].seatIDs = {"leaf"};
            if (kind == "amount") ++order.totalAmount;
            if (kind == "missing-last") ++order.expectedLegCount;
            if (kind == "partial-seat-conflict") {
                order.legs[0].seatIDs.append("solo");
                order.passengerNames.append("同行");
                order.ticketCount = 2;
                order.totalAmount *= 2;
            }
            return {Code::Success, {}};
        }, result);
        QVERIFY(!status.ok());
        if (kind == "partial-seat-conflict") QCOMPARE(status.code, Code::SeatConflict);
        if (kind == "duplicate-manager-id") QCOMPARE(status.code, Code::DuplicateID);
        QCOMPARE(matrix(live.trains), before);
        QCOMPARE(live.orders.getOrderCount(), 1u);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        QVERIFY(result.orderID.isEmpty());
    }

    void noSeatsOnLastLeg()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto trip = connection();
        trip.legs[1].preference.seatClass = SeatClass::Business;
        auto before = matrix(app.trainManager());
        Order result;
        QCOMPARE(app.bookings().createBooking(trip, result).code, Code::InsufficientSeats);
        QCOMPARE(matrix(app.trainManager()), before);
        QVERIFY(app.bookings().getBookingHistory().isEmpty());
    }

    void twoInstancesAndSameRevisionEdit()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController a(dir.path(), now), b(dir.path(), now);
        a.initialize();
        b.initialize();
        Order result;
        QVERIFY(a.bookings().createBooking(request(), result).ok());
        QCOMPARE(b.bookings().createBooking(request(), result).code, Code::DuplicateRequest);
        QCOMPARE(b.bookings().createBooking(request("two"), result).code, Code::StaleState);
        QCOMPARE(b.revision(), 0);
        QVERIFY(b.reloadTrains().ok());
        QCOMPARE(b.bookings().createBooking(request(), result).code, Code::DuplicateRequest);
        QVERIFY(b.bookings().createBooking(request("two"), result).ok());
        QVERIFY(a.reloadTrains().ok());
        QVERIFY(fixture::write(dir, "state.json", fixture::read(dir, "state.json") + "\n"));
        QCOMPARE(a.bookings().createBooking(request("three"), result).code, Code::StaleState);
        QCOMPARE(a.revision(), 2);
    }

    void processLock()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        QProcess other;
        other.start(QCoreApplication::applicationFilePath(), {"--child", dir.path(), "hold"});
        QVERIFY(other.waitForReadyRead(10000));
        QCOMPARE(other.readLine().trimmed(), "locked");
        Order order;
        QCOMPARE(app.bookings().createBooking(request(), order).code, Code::Locked);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
        other.write("\n");
        QVERIFY(other.waitForFinished(10000));
        QVERIFY(app.bookings().createBooking(request(), order).ok());
    }

    void exitBetweenCommitAndSwap()
    {
        QTemporaryDir dir;
        install(dir);
        QProcess childProcess;
        childProcess.start(QCoreApplication::applicationFilePath(), {"--child", dir.path(), "stop-after-commit"});
        QVERIFY(childProcess.waitForFinished(15000));
        QCOMPARE(childProcess.exitCode(), 86);
        ApplicationController reopened(dir.path(), now);
        reopened.initialize();
        QVERIFY2(reopened.trainStatus().ok(), qPrintable(reopened.trainStatus().message));
        QCOMPARE(reopened.revision(), 1);
        QCOMPARE(reopened.orderCount(), 1u);
        const auto order = reopened.bookings().getBookingHistory().first();
        QCOMPARE(order.legs.size(), 2);
        QCOMPARE(matrix(reopened.trainManager()).at(3).at(0), order.orderID);
        QCOMPARE(matrix(reopened.trainManager()).at(11).at(2), order.orderID);
        Order duplicate;
        QVERIFY(reopened.bookings().createBooking(connection(), duplicate).ok());
        QCOMPARE(duplicate.orderID,order.orderID);
        QCOMPARE(reopened.orderCount(),1u);
        QCOMPARE(reopened.revision(),1);
    }

    void restartNewProcess()
    {
        QTemporaryDir dir;
        install(dir);
        QByteArray first;
        for (const auto &action : {QString("create"), QString("reopen")}) {
            QProcess process;
            process.start(QCoreApplication::applicationFilePath(), {"--child", dir.path(), action});
            QVERIFY(process.waitForFinished(15000));
            QCOMPARE(process.exitStatus(), QProcess::NormalExit);
            QCOMPARE(process.exitCode(), 0);
            QVERIFY2(process.readAllStandardError().isEmpty(), "子进程产生诊断信息");
            const auto bytes = process.readAllStandardOutput();
            QVERIFY(!bytes.isEmpty());
            if (action == "create") first = bytes;
            else QCOMPARE(bytes, first);
        }
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 4 && app.arguments()[1] == "--child")
        return child(app.arguments()[2], app.arguments()[3]);
    TransactionTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_transaction.moc"
