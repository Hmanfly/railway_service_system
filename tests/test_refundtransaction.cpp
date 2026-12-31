// 退票故障、跨实例串行化和提交点中断。所有子进程只访问父进程的临时目录。
#include "RefundFixtures.h"
#include "TransactionFiles.h"
#include <QProcess>
#include <QTest>
#include <iostream>

using namespace refundFixture;
namespace {
// 暂停在真实退票写入期间，精确制造其他实例购票或退票的竞争，不用定时延迟猜时序。
class PausedFile final : public QSaveFile {
public:
    using QSaveFile::QSaveFile;
protected:
    qint64 writeData(const char *bytes, qint64 length) override
    {
        std::cout << "locked" << std::endl;
        std::cin.get();
        return QSaveFile::writeData(bytes, length);
    }
};

int child(const QString &path, const QString &action)
{
    ApplicationController app(path, now, [&](const QString &name) -> std::unique_ptr<QSaveFile> {
        if (action == "crash") return std::make_unique<StopAfterCommit>(name);
        if (action == "pause") return std::make_unique<PausedFile>(name);
        return std::make_unique<QSaveFile>(name);
    });
    app.initialize();
    if (!app.trainStatus().ok() || app.orderCount() != 1) return 1;
    const auto order = app.bookings().getBookingHistory().first();
    RefundResult result;
    if (!app.refunds().refundOrder(refund(order), result).ok()) return 2;
    if (app.revision() != (action == "restart" ? 3 : 2) || result.duplicate != (action == "restart")) return 3;
    const auto saved = app.bookings().findBooking(order.orderID).value();
    if (saved.status != OrderStatus::REFUNDED || !saved.refund) return 4;
    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    // 重启多一个事件确认修订，上面单独断言。其余库存与原凭证仍逐字节比对。
    out << matrix(app.trainManager()) << saved.orderID << saved.totalAmount
        << saved.createTime << saved.passengerNames << saved.phoneNumber << saved.refund->refundID
        << saved.refund->refundTime << saved.refund->refundAmount << saved.refund->refundedTicketCount;
    for (const auto &leg : saved.legs)
        out << leg.runID << leg.fromIndex << leg.toIndex << leg.seatIDs << leg.farePerTicket << int(leg.seatClass);
    std::cout << bytes.toBase64().constData() << std::endl;
    return 0;
}
} // namespace

class RefundTransactionTest : public QObject {
    Q_OBJECT
private slots:
    void failure_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"disk-error", "short-write", "commit-error", "backup-path",
             "candidate-time", "inventory-replay", "state-digest", "train-digest",
             "unrecorded-occupancy", "migration-commit"})
            QTest::newRow(name) << QString(name);
    }

    void failure()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        bool inject = false;
        auto time = now();
        ApplicationController app(dir.path(), [&] { return time; },
                [&](const QString &path) -> std::unique_ptr<QSaveFile> {
            if (inject) return std::make_unique<FaultFile>(path, kind);
            return std::make_unique<QSaveFile>(path);
        });
        app.initialize();
        const auto original = buy(app, connection());
        const auto query = refund(original);
        auto code = Code::WriteError;
        if (kind == "backup-path") {
            QVERIFY(fixture::write(dir, "backup", "blocked"));
        } else if (kind == "candidate-time") {
            time = now().addSecs(20);
            buy(app);
            time = now().addSecs(1); // 可退首单，但候选快照不能早于第二笔成交。
            code = Code::InvalidData;
        } else if (kind == "inventory-replay") {
            auto root = state(dir);
            auto entry = root["orders"].toArray().first().toObject();
            auto legs = entry["legs"].toArray();
            auto last = legs.last().toObject();
            last["seatIDs"] = QJsonArray{"unknown", "solo"};
            legs[1] = last;
            entry["legs"] = legs;
            root["orders"] = QJsonArray{entry};
            QVERIFY(replace(dir, root));
            code = Code::InventoryUnavailable;
        } else if (kind.endsWith("digest")) {
            const QString file = kind == "state-digest" ? "state.json" : "trains.json";
            QVERIFY(fixture::write(dir, file, fixture::read(dir, file) + " "));
            code = Code::StaleState;
        } else if (kind == "unrecorded-occupancy") {
            QVERIFY(SeatAllocator::reserveSeats(app.trainManager(),
                {inventoryFixture::plan(0, 1, {"solo"})}, "foreign").ok());
            QVERIFY(!app.refunds().validateRefundRequest(query).ok());
            code = Code::StaleState;
        } else if (kind == "migration-commit") {
            QVERIFY(replace(dir, legacy(dir)));
            QVERIFY(app.reloadTrains().ok());
        }
        const auto before = matrix(app.trainManager());
        const auto bytes = fixture::read(dir, "state.json");
        const auto revision = app.revision();
        int events = 0;
        app.setInventoryChangeListener([&](const auto &) { ++events; });
        inject = true;
        RefundResult result;
        QCOMPARE(app.refunds().refundOrder(query, result).code, code);
        QVERIFY(!result.success && result.record.refundID.isEmpty());
        QCOMPARE(events, 0);
        QCOMPARE(app.revision(), revision);
        const auto saved = app.bookings().findBooking(original.orderID).value();
        QVERIFY(!saved.refund && occupiesInventory(saved.status));
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        if (kind == "migration-commit") QCOMPARE(fixture::read(dir, "backup/state.json"), bytes);
    }

    void stalePreview()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController first(dir.path(), now), second(dir.path(), now);
        first.initialize();
        const auto query = refund(buy(first));
        RefundPreview shown;
        QVERIFY(first.refunds().previewRefund(query, shown).ok());
        second.initialize();
        buy(second, request("other"));
        const auto bytes = fixture::read(dir, "state.json");
        RefundResult result;
        QCOMPARE(first.refunds().refundOrder(query, result, &shown.confirmation).code, Code::StaleState);
        QVERIFY(first.reloadTrains().ok());
        QCOMPARE(first.refunds().refundOrder(query, result, &shown.confirmation).code, Code::StaleState);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        QVERIFY(first.refunds().previewRefund(query, shown).ok());
        QVERIFY(first.refunds().refundOrder(query, result, &shown.confirmation).ok());
    }

    void rejectReboundConfirmation_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"order", "key", "state-same-revision", "train-same-revision"})
            QTest::newRow(name) << QString(name);
    }

    void rejectReboundConfirmation()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto query = refund(buy(app));
        const auto another = buy(app, request("other"));
        RefundPreview preview;
        QVERIFY(app.refunds().previewRefund(query, preview).ok());
        if (kind == "order") query.orderID = another.orderID;
        if (kind == "key") query.idempotencyKey = "changed";
        if (kind.endsWith("revision")) {
            const QString file = kind.startsWith("state") ? "state.json" : "trains.json";
            QVERIFY(fixture::write(dir, file, fixture::read(dir, file) + " "));
            QVERIFY(app.reloadTrains().ok());
        }
        const auto raw = fixture::read(dir, "state.json");
        RefundResult result;
        QCOMPARE(app.refunds().refundOrder(query, result, &preview.confirmation).code, Code::StaleState);
        QCOMPARE(fixture::read(dir, "state.json"), raw);
        QCOMPARE(app.revision(), 2);
    }

    void keyAndIdentity()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto first = buy(app);
        const auto second = buy(app, request("other"));
        RefundResult result;
        QVERIFY(app.refunds().refundOrder(refund(first), result).ok());
        const auto id = result.record.refundID;
        const auto bytes = fixture::read(dir, "state.json");
        auto wrong = refund(first);
        wrong.phoneNumber = "13000000001";
        QVERIFY(!app.refunds().refundOrder(wrong, result).ok());
        QVERIFY(result.record.refundID.isEmpty() && !result.success);
        QCOMPARE(app.refunds().refundOrder(refund(second), result).code, Code::DuplicateRequest);
        QVERIFY(!app.refunds().refundOrder(refund(first, "another"), result).ok());
        QVERIFY(result.message.contains("已退票"));
        Order ticket;
        QCOMPARE(app.bookings().createBooking(request("refund-1"), ticket).code, Code::DuplicateRequest);
        QCOMPARE(app.bookings().createBooking(request(), ticket).code, Code::DuplicateRequest);
        QVERIFY(app.reloadTrains().ok());
        QVERIFY(app.refunds().refundOrder(refund(first), result).ok());
        QVERIFY(result.duplicate && result.record.refundID == id);
        QCOMPARE(app.revision(), 3);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
    }

    void concurrentWriters_data()
    {
        QTest::addColumn<bool>("purchase");
        QTest::newRow("refund-refund") << false;
        QTest::newRow("refund-purchase") << true;
    }

    void concurrentWriters()
    {
        QFETCH(bool, purchase);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto sold = buy(app, connection());
        const auto bytes = fixture::read(dir, "state.json");
        QProcess worker;
        worker.start(QCoreApplication::applicationFilePath(), {"--child", dir.path(), "pause"});
        QVERIFY(worker.waitForReadyRead(15000));
        QCOMPARE(worker.readLine().trimmed(), "locked");
        RefundResult reply;
        Order other;
        auto submit = [&] {
            return purchase ? app.bookings().createBooking(request(), other)
                            : app.refunds().refundOrder(refund(sold, "different"), reply);
        };
        QCOMPARE(submit().code, Code::Locked);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        worker.write("x");
        QVERIFY(worker.waitForFinished(15000));
        QCOMPARE(worker.exitCode(), 0);
        QVERIFY(worker.readAllStandardError().isEmpty());
        const auto committed = fixture::read(dir, "state.json");
        QCOMPARE(submit().code, Code::StaleState);
        QVERIFY(app.refunds().refundOrder(refund(sold), reply).ok());
        QVERIFY(reply.duplicate);
        QCOMPARE(fixture::read(dir, "state.json"), committed);
        QVERIFY(app.reloadTrains().ok());
        QCOMPARE(app.revision(), 2);
        QCOMPARE(submit().ok(), purchase);
        QCOMPARE(app.revision(), purchase ? 3 : 2);
    }

    void processRecovery_data()
    {
        QTest::addColumn<bool>("crash");
        QTest::newRow("clean-exit") << false;
        QTest::newRow("after-commit-before-swap") << true;
    }

    void processRecovery()
    {
        QFETCH(bool, crash);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto empty = matrix(app.trainManager());
        const auto order = buy(app, connection());
        QByteArray first;
        for (const QString &action : {QString(crash ? "crash" : "commit"), QString("restart")}) {
            QProcess worker;
            worker.start(QCoreApplication::applicationFilePath(), {"--child", dir.path(), action});
            QVERIFY(worker.waitForFinished(15000));
            QCOMPARE(worker.exitStatus(), QProcess::NormalExit);
            QCOMPARE(worker.exitCode(), action == "crash" ? 86 : 0);
            QVERIFY(worker.readAllStandardError().isEmpty());
            if (action != "restart") first = worker.readAllStandardOutput();
            else if (!crash) {
                QVERIFY(!first.isEmpty());
                QCOMPARE(worker.readAllStandardOutput(), first);
            }
        }
        QVERIFY(app.reloadTrains().ok());
        QCOMPARE(app.revision(), 3);
        QCOMPARE(matrix(app.trainManager()), empty);
        QVERIFY(app.refunds().findRefundRecord(order.orderID, order.phoneNumber));
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 4 && app.arguments()[1] == "--child")
        return child(app.arguments()[2], app.arguments()[3]);
    RefundTransactionTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_refundtransaction.moc"
