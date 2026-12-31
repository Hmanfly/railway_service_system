// 失败后逐项验证正式库存、序号、候补、日志、事件及原文件没有被候选状态污染。
#include "WaitFixtures.h"
#include "TransactionFiles.h"
#include <QLockFile>
#include <QTest>
#include <limits>
using namespace waitFixture;

class WaitTransactionTest : public QObject {
    Q_OBJECT
private slots:
    void rollback_data()
    {
        QTest::addColumn<QString>("kind");
        for (const char *name : {"disk-error","short-write","commit","lock","revision","digest","trains",
                                  "inventory","number","candidate","second-order"})
            QTest::newRow(name) << QString(name);
    }
    void rollback()
    {
        QFETCH(QString, kind);
        QTemporaryDir dir;
        install(dir);
        QString fault;
        ApplicationController app(dir.path(), now, [&](const QString &path) -> std::unique_ptr<QSaveFile> {
            if (!fault.isEmpty()) return std::make_unique<FaultFile>(path, fault);
            return std::make_unique<QSaveFile>(path);
        });
        app.initialize();
        const auto old = buy(app, request("all", 6));
        auto w = join(app);
        if (kind == "second-order") join(app, request("later"));
        release(app, old);
        QLockFile lock(dir.filePath("state.json.lock"));
        if (kind == "lock") QVERIFY(lock.tryLock());
        if (kind == "disk-error" || kind == "short-write" || kind == "commit") fault = kind;
        if (kind == "digest" || kind == "trains") {
            const auto path = kind == "digest" ? "state.json" : "trains.json";
            QVERIFY(fixture::write(dir, path, fixture::read(dir, path) + " "));
        }
        if (kind == "revision") {
            auto root = state(dir);
            root["revision"] = app.revision() + 1;
            QVERIFY(replace(dir, root));
        }
        if (kind == "inventory") {
            QVERIFY(SeatAllocator::reserveSeats(app.trainManager(), {inventoryFixture::plan(0, 1, {"solo"})}, "other").ok());
        }
        if (kind == "number" || kind == "second-order" || kind == "candidate") {
            auto root = state(dir);
            if (kind == "candidate") {
                // 已合法的历史订单键与自动出票键冲突，触发候选重建失败。
                auto entry = root["orders"].toArray().first().toObject();
                entry["idempotencyKey"] = "fulfill-" + w.waitID;
                root["orders"] = QJsonArray{entry};
            } else {
                root["nextOrderSequence"] = std::numeric_limits<qint64>::max() - int(kind == "second-order");
            }
            QVERIFY(replace(dir, root));
            QVERIFY(app.reloadTrains().ok());
        }
        auto before = matrix(app.trainManager());
        auto bytes = fixture::read(dir, "state.json");
        auto revision = app.revision();
        auto count = app.logs().size();
        auto result = app.processWaitlist();
        QVERIFY(!result.ok());
        if (kind == "lock") QCOMPARE(result.code, Code::Locked);
        if (kind == "digest" || kind == "revision" || kind == "trains") QCOMPARE(result.code, Code::StaleState);
        QCOMPARE(app.revision(), revision);
        QCOMPARE(app.orderCount(), 1u);
        QCOMPARE(app.logs().size(), count);
        QCOMPARE(app.lastScan().revision, 0);
        QCOMPARE(app.pendingCount(), 1);
        QCOMPARE(app.waitlist().findWaitOrder(w.waitID)->attemptCount, 0);
        QCOMPARE(app.waitlist().findWaitOrder(w.waitID)->status, WaitStatus::WAITING);
        QCOMPARE(matrix(app.trainManager()), before);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        if (!fault.isEmpty()) {
            fault.clear();
            QVERIFY(app.processWaitlist().ok());
            QCOMPARE(app.waitlist().findWaitOrder(w.waitID)->status, WaitStatus::FULFILLED);
        }
    }

    void failedUserChanges()
    {
        QTemporaryDir dir;
        install(dir);
        bool fail = false;
        ApplicationController app(dir.path(), now, [&](const QString &path) -> std::unique_ptr<QSaveFile> {
            if (fail) return std::make_unique<FaultFile>(path, "commit");
            return std::make_unique<QSaveFile>(path);
        });
        app.initialize();
        const auto old = buy(app, request("all", 6));
        WaitOrder out;
        fail = true;
        QVERIFY(!app.waitlist().createWaitOrder(request("join"), out).ok());
        QVERIFY(app.waitlist().getWaitingList().isEmpty());
        fail = false;
        out = join(app);
        QCOMPARE(out.sequenceNumber, 1);
        fail = true;
        QVERIFY(!app.waitlist().cancelWaitOrder(out.waitID, out.phoneNumber).ok());
        RefundResult result;
        QVERIFY(!app.refunds().refundOrder(refund(old), result).ok());
        QCOMPARE(app.pendingCount(), 0);
        QCOMPARE(app.logs().size(), 2);
        QCOMPARE(app.waitlist().getWaitingList().size(), 1);
    }
};
QTEST_GUILESS_MAIN(WaitTransactionTest)
#include "test_waitlisttransaction.moc"
