// 鉴别 FIFO、删除及移动后的头尾状态，同时验证候补编号可从外部指定。
#include "models/WaitOrder.h"
#include "structures/LinkedQueue.h"

#include <QTest>
#include <QVector>
#include <memory>
#include <type_traits>

using rail::LinkedQueue;
using rail::WaitOrder;

namespace {

using IntQueue = LinkedQueue<int>;
static_assert(!std::is_copy_constructible_v<IntQueue> && !std::is_copy_assignable_v<IntQueue>);
static_assert(std::is_nothrow_move_constructible_v<IntQueue> && std::is_nothrow_move_assignable_v<IntQueue>);

QVector<int> values(const IntQueue &queue)
{
    QVector<int> result;
    queue.forEach([&](int item) { result.append(item); });
    return result;
}

} // namespace

class QueueTest : public QObject {
    Q_OBJECT

private slots:
    void emptyQueue()
    {
        IntQueue queue;
        QVERIFY(queue.empty());
        QCOMPARE(queue.size(), 0u);
        QVERIFY(!queue.front());
        QVERIFY(!queue.dequeue());
        QVERIFY(!queue.removeByID(7));
        QCOMPARE(queue.removeIf([](int) { return true; }), 0u);
        queue.clear();
        QVERIFY(values(queue).isEmpty());
    }

    void frontAndFifo()
    {
        IntQueue queue;
        for (int id : {4, 2, 9})
            queue.enqueue(id);
        const auto &view = queue;
        QCOMPARE(view.size(), 3u);
        for (int id : {4, 2, 9}) {
            QVERIFY(view.front());
            QCOMPARE(*view.front(), id);
            QCOMPARE(queue.dequeue().value_or(-1), id);
        }
        QVERIFY(view.empty());
        QVERIFY(!view.front());
    }

    void interleavedOperations()
    {
        IntQueue queue;
        for (int i = 0; i < 1000; ++i) {
            queue.enqueue(i);
            if (i >= 3)
                QCOMPARE(queue.dequeue().value_or(-1), i - 3);
        }
        QCOMPARE(values(queue), QVector<int>({997, 998, 999}));
        QCOMPARE(queue.size(), 3u);
    }

    void removeMiddleAndKeepSequence()
    {
        LinkedQueue<WaitOrder> queue;
        for (int i = 1; i <= 3; ++i) {
            WaitOrder request;
            request.waitID = QString("request-%1").arg(i);
            request.sequenceNumber = i;
            queue.enqueue(request);
        }
        QVERIFY(queue.removeByID("request-2", &WaitOrder::waitID));
        QVERIFY(!queue.removeByID("request-2", &WaitOrder::waitID));
        QVector<qint64> sequence;
        queue.forEach([&](const WaitOrder &item) { sequence.append(item.sequenceNumber); });
        QCOMPARE(sequence, QVector<qint64>({1, 3}));
        QCOMPARE(queue.size(), 2u);
    }

    void removeTailAndAppend()
    {
        IntQueue queue;
        for (int id : {1, 2, 3})
            queue.enqueue(id);
        QVERIFY(queue.removeByID(3));
        queue.enqueue(4);
        QCOMPARE(values(queue), QVector<int>({1, 2, 4}));
        QVERIFY(queue.removeByID(1));
        QCOMPARE(queue.dequeue().value_or(-1), 2);
        QCOMPARE(queue.dequeue().value_or(-1), 4);
        QVERIFY(queue.empty());
    }

    void removeLastAndReuse()
    {
        IntQueue queue;
        queue.enqueue(1);
        QVERIFY(queue.removeByID(1));
        QVERIFY(!queue.front());
        QVERIFY(queue.empty());
        queue.enqueue(2);
        QCOMPARE(queue.dequeue().value_or(-1), 2);
        QVERIFY(!queue.dequeue());
        queue.enqueue(3);
        QCOMPARE(values(queue), QVector<int>({3}));
    }

    void duplicatesAndConsecutiveMatches()
    {
        IntQueue queue;
        for (int id : {7, 2, 7, 7, 3, 7, 7})
            queue.enqueue(id);
        QVERIFY(queue.removeByID(7));
        QCOMPARE(values(queue), QVector<int>({2, 7, 7, 3, 7, 7}));
        QCOMPARE(queue.removeIf([](int id) { return id == 7; }), 4u);
        queue.enqueue(4);
        QCOMPARE(values(queue), QVector<int>({2, 3, 4}));
        QCOMPARE(queue.removeIf([](int) { return true; }), 3u);
        QVERIFY(!queue.front());
        queue.enqueue(5);
        QCOMPARE(values(queue), QVector<int>({5}));
    }

    void clearAndReuse()
    {
        IntQueue queue;
        for (int i = 0; i < 100000; ++i)
            queue.enqueue(i);
        queue.clear();
        queue.clear();
        QVERIFY(queue.empty());
        QVERIFY(!queue.front());
        queue.enqueue(1);
        queue.forEach([](int &id) { ++id; });
        QCOMPARE(queue.dequeue().value_or(-1), 2);
    }

    void moveAndReuse()
    {
        IntQueue source;
        source.enqueue(1);
        IntQueue moved(std::move(source));
        QVERIFY(!source.front() && source.empty());
        source.enqueue(8);
        moved.enqueue(2);
        IntQueue target;
        target.enqueue(-1);
        target = std::move(moved);
        QVERIFY(!moved.front() && moved.empty());
        moved.enqueue(9);
        target.enqueue(3);
        QCOMPARE(values(source), QVector<int>({8}));
        QCOMPARE(values(moved), QVector<int>({9}));
        QCOMPARE(values(target), QVector<int>({1, 2, 3}));
    }

    void moveOnlyAndLifetime()
    {
        LinkedQueue<std::unique_ptr<int>> queue;
        queue.enqueue(std::make_unique<int>(42));
        auto item = queue.dequeue();
        QVERIFY(item && *item);
        QCOMPARE(**item, 42);
        QVERIFY(queue.empty());

        std::weak_ptr<int> lifetime;
        {
            LinkedQueue<std::shared_ptr<int>> resources;
            resources.enqueue(std::make_shared<int>(1));
            lifetime = *resources.front();
            resources.clear();
            QVERIFY(lifetime.expired());
            resources.enqueue(std::make_shared<int>(2));
            lifetime = *resources.front();
            QVERIFY(!lifetime.expired());
        }
        QVERIFY(lifetime.expired());
    }
};

QTEST_APPLESS_MAIN(QueueTest)
#include "test_queue.moc"
