// 独立进程在写入中、提交后交换前退出，或持锁暂停。父进程不依赖定时猜测竞争顺序。
#include "WaitFixtures.h"
#include "TransactionFiles.h"
#include <QProcess>
#include <QTest>
#include <iostream>
using namespace waitFixture;
namespace {
class Barrier final : public QSaveFile {
public:
    Barrier(const QString &path, bool stop) : QSaveFile(path), m_stop(stop) {}
protected:
    qint64 writeData(const char *p, qint64 n) override
    {
        if (m_stop) std::_Exit(85);
        std::cout << "locked" << std::endl;
        std::cin.get();
        return QSaveFile::writeData(p, n);
    }
private:
    bool m_stop;
};

int worker(const QString &dir, const QString &mode)
{
    bool refunding = false;
    ApplicationController app(dir, now, [&](const QString &file) -> std::unique_ptr<QSaveFile> {
        if (mode == "after" || refunding) return std::make_unique<StopAfterCommit>(file);
        if (mode == "before" || mode == "pause") return std::make_unique<Barrier>(file, mode == "before");
        return std::make_unique<QSaveFile>(file);
    });
    app.initialize();
    if (!app.schedulerStatus().ok()) return 1;
    if (mode == "refund") {
        refunding = true;
        release(app, app.bookings().getBookingHistory().first());
        return 2;
    }
    return app.orderCount() == 2 && app.waitlist().history().size() == 1 && !app.pendingCount() ? 0 : 3;
}
} // namespace

class OutboxTest : public QObject {
    Q_OBJECT
private slots:
    void interrupt_data()
    {
        QTest::addColumn<QString>("mode");
        for (const char *name : {"refund", "before", "after", "clean"})
            QTest::newRow(name) << QString(name);
    }
    void interrupt()
    {
        QFETCH(QString, mode);
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        const auto old = buy(app, request("sold", 6));
        const auto w = join(app);
        if (mode != "refund") release(app, old);
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {"--child", dir.path(), mode});
        QVERIFY(child.waitForFinished(15000));
        QCOMPARE(child.exitCode(), mode == "before" ? 85 : mode == "clean" ? 0 : 86);
        QVERIFY(child.readAllStandardError().isEmpty());
        auto saved = state(dir);
        const bool done = mode == "after" || mode == "clean";
        QCOMPARE(saved["pendingInventoryEvents"].toArray().size(), int(!done));
        QCOMPARE(saved["orders"].toArray().size(), done ? 2 : 1);
        child.start(QCoreApplication::applicationFilePath(), {"--child", dir.path(), "restart"});
        QVERIFY(child.waitForFinished(15000));
        QCOMPARE(child.exitCode(), 0);
        QVERIFY(child.readAllStandardError().isEmpty());
        const auto bytes = fixture::read(dir, "state.json");
        ApplicationController check(dir.path(), now);
        check.initialize();
        QVERIFY(check.schedulerStatus().ok());
        QCOMPARE(check.logs(OperationType::Fulfilled).size(), 1);
        QCOMPARE(check.logs(OperationType::EventProcessed).size(), 1);
        const auto id = check.waitlist().findWaitOrder(w.waitID)->fulfilledOrderID;
        QCOMPARE(check.bookings().findBooking(id)->ticketCount, 2);
        QCOMPARE(check.orderCount(), 2u);
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
    }

    void concurrentConsumers()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        pending(app);
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {"--child", dir.path(), "pause"});
        QVERIFY(child.waitForReadyRead(10000));
        QCOMPARE(child.readLine().trimmed(), "locked");
        auto locked = app.processWaitlist();
        child.write("x");
        QVERIFY(child.waitForFinished(10000));
        QCOMPARE(child.exitCode(), 0);
        QCOMPARE(locked.code, Code::Locked);
        QCOMPARE(app.processWaitlist().code, Code::StaleState);
        QVERIFY(app.reloadTrains().ok());
        QVERIFY(app.processWaitlist().ok());
        QCOMPARE(app.orderCount(), 2u);
        QCOMPARE(app.logs(OperationType::Fulfilled).size(), 1);
    }

    void orderedBatchAndReplay()
    {
        QTemporaryDir dir;
        install(dir);
        ApplicationController app(dir.path(), now);
        app.initialize();
        auto a = buy(app, request("a", 3)), b = buy(app, request("b", 3));
        auto first = join(app, request("first", 3)), second = join(app, request("second", 3));
        auto x = release(app, b), y = release(app, a);
        const QStringList ids{x.record.refundID, y.record.refundID};
        QCOMPARE(app.pendingCount(), 2);
        const auto events = state(dir)["pendingInventoryEvents"].toArray();
        QCOMPARE(events.first().toObject()["eventID"].toString(), ids.first());
        QCOMPARE(events.last().toObject()["eventID"].toString(), ids.last());
        QVERIFY(app.processWaitlist().ok());
        QCOMPARE(app.lastScan().events, ids);
        QCOMPARE(state(dir)["processedInventoryEventIDs"].toArray(), QJsonArray::fromStringList(ids));
        const auto f = app.waitlist().findWaitOrder(first.waitID).value();
        const auto s = app.waitlist().findWaitOrder(second.waitID).value();
        QVERIFY(!f.fulfilledOrderID.isEmpty() && !s.fulfilledOrderID.isEmpty());
        QVERIFY(f.fulfilledOrderID != s.fulfilledOrderID);
        auto bytes = fixture::read(dir, "state.json");
        QVERIFY(release(app, b).duplicate);
        QVERIFY(app.processWaitlist().ok());
        QCOMPARE(fixture::read(dir, "state.json"), bytes);
        // 已处理编号重新出现在待处理集合属于损坏输入，拒绝覆盖。
        auto invalid = state(dir);
        invalid["pendingInventoryEvents"] = events;
        QVERIFY(replace(dir, invalid));
        QVERIFY(!app.reloadTrains().ok());
        QCOMPARE(app.orderCount(), 4u);
    }
};
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 4 && app.arguments()[1] == "--child") return worker(app.arguments()[2], app.arguments()[3]);
    OutboxTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "test_inventoryoutbox.moc"
