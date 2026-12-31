// 通过值、节点内元素地址、资源寿命及删除后的再次尾插验证单链表不变量。
#include "structures/SinglyLinkedList.h"

#include <QTest>
#include <QVector>
#include <memory>
#include <stdexcept>
#include <type_traits>

using rail::SinglyLinkedList;

namespace {

using IntList = SinglyLinkedList<int>;
static_assert(!std::is_copy_constructible_v<IntList> && !std::is_copy_assignable_v<IntList>);
static_assert(std::is_nothrow_move_constructible_v<IntList> && std::is_nothrow_move_assignable_v<IntList>);

QVector<int> values(const IntList &list)
{
    QVector<int> result;
    list.forEach([&](int item) { result.append(item); });
    return result;
}

} // namespace

class LinkedListTest : public QObject {
    Q_OBJECT

private slots:
    void emptyList()
    {
        IntList list;
        QVERIFY(list.empty());
        QCOMPARE(list.size(), 0u);
        QVERIFY(!list.find([](int) { return true; }));
        QVERIFY(!list.remove(1));
        QCOMPARE(list.removeIf([](int) { return true; }), 0u);
        list.mergeSort();
        list.clear();
        QVERIFY(values(list).isEmpty());
    }

    void insertAtBothEnds()
    {
        IntList list;
        list.pushFront(2);
        list.pushBack(3);
        list.pushFront(1);
        list.pushBack(4);
        QCOMPARE(values(list), QVector<int>({1, 2, 3, 4}));
        QCOMPARE(list.size(), 4u);
    }

    void findAndTraverse()
    {
        IntList list;
        list.pushBack(2);
        list.pushBack(4);
        auto *first = list.find([](int value) { return value % 2 == 0; });
        QVERIFY(first);
        QCOMPARE(*first, 2);
        *first = 1;
        list.forEach([](int &value) { ++value; });
        const auto &view = list;
        QVERIFY(view.find([](int value) { return value == 5; }));
        QVERIFY(!view.find([](int value) { return value == 4; }));
        QCOMPARE(values(view), QVector<int>({2, 5}));
    }

    void removeHeadMiddleTail()
    {
        IntList list;
        for (int value : {1, 2, 3, 4, 5})
            list.pushBack(value);
        QVERIFY(list.remove(1));
        QVERIFY(list.remove(3));
        QVERIFY(list.remove(5));
        QVERIFY(!list.remove(5));
        list.pushBack(6);
        QCOMPARE(values(list), QVector<int>({2, 4, 6}));
        QCOMPARE(list.size(), 3u);
    }

    void singleNodeAndReuse()
    {
        IntList list;
        list.pushBack(7);
        list.mergeSort();
        QCOMPARE(values(list), QVector<int>({7}));
        QVERIFY(list.remove(7));
        QVERIFY(list.empty());
        list.pushBack(8);
        list.clear();
        list.clear();
        list.pushFront(9);
        list.pushBack(10);
        QCOMPARE(values(list), QVector<int>({9, 10}));
    }

    void firstMatchAndAdjacentMatches()
    {
        IntList list;
        for (int value : {2, 1, 2, 2, 3, 2, 2})
            list.pushBack(value);
        QVERIFY(list.remove(2));
        QCOMPARE(values(list), QVector<int>({1, 2, 2, 3, 2, 2}));
        QCOMPARE(list.removeIf([](int value) { return value == 2; }), 4u);
        list.pushBack(4);
        QCOMPARE(values(list), QVector<int>({1, 3, 4}));
        QCOMPARE(list.removeIf([](int) { return true; }), 3u);
        list.pushBack(5);
        QCOMPARE(values(list), QVector<int>({5}));
    }

    void ascendingDescendingAndTail()
    {
        IntList list;
        for (int value : {5, 2, 1, 3, 4})
            list.pushBack(value);
        list.mergeSort();
        list.pushBack(6);
        QCOMPARE(values(list), QVector<int>({1, 2, 3, 4, 5, 6}));
        list.mergeSort(std::greater<>{});
        list.pushBack(0);
        QCOMPARE(values(list), QVector<int>({6, 5, 4, 3, 2, 1, 0}));
        QCOMPARE(list.size(), 7u);
    }

    void stableSortPreservesElementAddresses()
    {
        struct Record {
            int key;
            int index;
        };
        SinglyLinkedList<Record> list;
        const QVector<int> keys{2, 1, 2, 1, 1, 2};
        for (int i = 0; i < keys.size(); ++i)
            list.pushBack({keys[i], i});

        QVector<const Record *> addresses;
        list.forEach([&](const Record &item) { addresses.append(&item); });
        list.mergeSort([](const Record &left, const Record &right) { return left.key < right.key; });
        QVector<int> indices;
        list.forEach([&](const Record &item) {
            indices.append(item.index);
            QCOMPARE(&item, addresses.at(item.index));
        });
        QCOMPARE(indices, QVector<int>({1, 3, 4, 0, 2, 5}));
    }

    void exhaustiveShortLists()
    {
        // 穷举长度 0～7、键为 0/1/2 的所有序列，用频数验证没有丢项或增项。
        int combinations = 1;
        for (int length = 0; length <= 7; ++length) {
            for (int code = 0; code < combinations; ++code) {
                IntList list;
                int digits = code;
                int counts[3]{};
                for (int i = 0; i < length; ++i) {
                    ++counts[digits % 3];
                    list.pushBack(digits % 3);
                    digits /= 3;
                }
                QVector<int> expected;
                for (int key = 0; key < 3; ++key)
                    expected += QVector<int>(counts[key], key);
                list.mergeSort();
                list.pushBack(3);
                expected.append(3);
                QCOMPARE(values(list), expected);
                QCOMPARE(list.size(), static_cast<std::size_t>(length + 1));
            }
            combinations *= 3;
        }
    }

    void throwingComparisonKeepsAllNodes()
    {
        IntList list;
        for (int value : {4, 1, 3, 2})
            list.pushBack(value);
        int calls = 0;
        const auto compare = [&](int left, int right) {
            if (++calls == 4)
                throw std::runtime_error("comparison interrupted");
            return left < right;
        };
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, list.mergeSort(compare));
        QCOMPARE(list.size(), 4u);
        list.pushBack(5);
        list.mergeSort();
        QCOMPARE(values(list), QVector<int>({1, 2, 3, 4, 5}));
    }

    void moveAndReuse()
    {
        IntList source;
        source.pushFront(1);
        IntList moved(std::move(source));
        QVERIFY(source.empty());
        source.pushBack(9);
        moved.pushBack(2);
        IntList target;
        target.pushBack(-1);
        target = std::move(moved);
        QVERIFY(moved.empty());
        moved.pushBack(8);
        target.pushBack(3);
        QCOMPARE(values(source), QVector<int>({9}));
        QCOMPARE(values(moved), QVector<int>({8}));
        QCOMPARE(values(target), QVector<int>({1, 2, 3}));
    }

    void resourceLifetime()
    {
        std::weak_ptr<int> head;
        std::weak_ptr<int> tail;
        std::weak_ptr<int> remaining;
        {
            SinglyLinkedList<std::shared_ptr<int>> list;
            list.pushFront(std::make_shared<int>(1));
            list.pushBack(std::make_shared<int>(2));
            list.forEach([&](const auto &item) { (*item == 1 ? head : tail) = item; });
            QVERIFY(!head.expired() && !tail.expired());
            list.removeIf([](const auto &item) { return *item == 1; });
            QVERIFY(head.expired() && !tail.expired());
            list.clear();
            QVERIFY(tail.expired());
            list.pushBack(std::make_shared<int>(3));
            list.forEach([&](const auto &item) { remaining = item; });
            QVERIFY(!remaining.expired());
        }
        QVERIFY(remaining.expired());
    }

    void longChainUsesBoundedStack()
    {
        IntList list;
        constexpr int count = 100000;
        for (int i = count; i > 0; --i)
            list.pushBack(i);
        std::size_t comparisons = 0;
        list.mergeSort([&](int left, int right) {
            ++comparisons;
            return left < right;
        });
        QVERIFY(comparisons <= 17u * count); // ceil(log2(100000)) = 17
        int previous = 0;
        list.forEach([&](int item) { QCOMPARE(item, ++previous); });
        QCOMPARE(previous, count);
        list.clear();
        QVERIFY(list.empty());
    }
};

QTEST_APPLESS_MAIN(LinkedListTest)
#include "test_linkedlist.moc"
