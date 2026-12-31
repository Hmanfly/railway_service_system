// 验证物理座位全程可用、偏好分配和跨多段库存原子性。每项从独立夹具开始。
#include "InventoryFixtures.h"
#include <QTest>
#include <algorithm>
#include <utility>

using namespace inventoryFixture;
using Alloc = SeatAllocator;
using Code = ServiceResult::Code;

class SeatAllocatorTest : public QObject {
    Q_OBJECT

private slots:
    void segmentCountAndIndependentStorage()
    {
        auto train = run();
        for (const auto &seat : std::as_const(train.seats))
            QCOMPARE(seat.occupiedByOrderID, QStringList({"", "", ""}));
        train.seats[0].occupiedByOrderID[0] = "one";
        QVERIFY(train.seats[1].occupiedByOrderID[0].isEmpty());
        QCOMPARE(Alloc::initializeInventory(train).code, Code::InUse);
        QCOMPARE(train.seats[0].occupiedByOrderID[0], "one");
    }

    void invalidIntervals_data()
    {
        QTest::addColumn<int>("from");
        QTest::addColumn<int>("to");
        QTest::newRow("same") << 1 << 1;
        QTest::newRow("reverse") << 2 << 1;
        QTest::newRow("negative") << -1 << 2;
        QTest::newRow("past-end") << 0 << 4;
    }

    void invalidIntervals()
    {
        QFETCH(int, from);
        QFETCH(int, to);
        const auto train = run();
        int count = -1;
        QVERIFY(!Alloc::isSeatAvailable(train.seats[0], from, to));
        QCOMPARE(Alloc::countAvailableSeats(train, from, to, SeatClass::Second, count).code,
                 Code::InvalidInterval);
        QCOMPARE(count, -1);
        QVERIFY(!Alloc::validateSeatSelection(train, plan(from, to, {"solo"})).ok());
    }

    void exhaustiveSegmentMasks()
    {
        // 穷举三格的所有占用组合，独立使用位掩码验证半开区间。
        auto train = run();
        auto &seat = train.seats[0];
        for (int mask = 0; mask < 8; ++mask) {
            for (int i = 0; i < 3; ++i)
                seat.occupiedByOrderID[i] = (mask & (1 << i)) ? "busy" : "";
            for (int from = 0; from < 3; ++from) {
                for (int to = from + 1; to <= 3; ++to) {
                    const int range = (1 << to) - (1 << from);
                    QCOMPARE(Alloc::isSeatAvailable(seat, from, to), (mask & range) == 0);
                }
            }
        }
    }

    void countByClass_data()
    {
        QTest::addColumn<int>("type");
        QTest::addColumn<int>("expected");
        QTest::newRow("second") << int(SeatClass::Second) << 6;
        QTest::newRow("first") << int(SeatClass::First) << 1;
        QTest::newRow("business") << int(SeatClass::Business) << 1;
    }

    void countByClass()
    {
        QFETCH(int, type);
        QFETCH(int, expected);
        auto train = run();
        int count = -1;
        const auto seatClass = static_cast<SeatClass>(type);
        QVERIFY(Alloc::countAvailableSeats(train, 0, 3, seatClass, count).ok());
        QCOMPARE(count, expected);
        for (auto &seat : train.seats)
            seat.occupiedByOrderID.fill("occupied");
        QVERIFY(Alloc::countAvailableSeats(train, 0, 3, seatClass, count).ok());
        QCOMPARE(count, 0);
        train.seats.clear();
        QVERIFY(Alloc::countAvailableSeats(train, 0, 3, seatClass, count).ok());
        QCOMPARE(count, 0);
    }

    void cannotCombineFragmentedSeats()
    {
        auto train = run();
        train.seats.resize(2);
        train.seats[0].occupiedByOrderID[0] = "A";
        train.seats[1].occupiedByOrderID[1] = "B";
        int count = -1;
        for (int i = 0; i < 2; ++i) {
            QVERIFY(Alloc::countAvailableSeats(train, i, i + 1, SeatClass::Second, count).ok());
            QCOMPARE(count, 1);
        }
        QVERIFY(Alloc::countAvailableSeats(train, 0, 2, SeatClass::Second, count).ok());
        QCOMPARE(count, 0);
        train.seats[1].occupiedByOrderID.clear();
        QCOMPARE(Alloc::countAvailableSeats(train, 0, 1, SeatClass::Second, count).code,
                 Code::InventoryUnavailable);
    }

    void ignoreOnlyOwnOrder()
    {
        auto seat = run().seats[0];
        seat.occupiedByOrderID = {"current", "", "other"};
        QVERIFY(!Alloc::isSeatAvailable(seat, 0, 2));
        QVERIFY(Alloc::isSeatAvailable(seat, 0, 2, "current"));
        QVERIFY(!Alloc::isSeatAvailable(seat, 0, 3, "current"));
    }

    void preferences_data()
    {
        QTest::addColumn<int>("quantity");
        QTest::addColumn<int>("position");
        QTest::addColumn<int>("car");
        QTest::addColumn<bool>("relax");
        QTest::addColumn<QStringList>("expected");
        const int window = int(SeatPosition::Window);
        const int aisle = int(SeatPosition::Aisle);
        QTest::newRow("single") << 1 << -1 << 0 << false << QStringList{"solo"};
        QTest::newRow("adjacent") << 2 << -1 << 0 << false << QStringList{"ocean", "stone"};
        QTest::newRow("triple") << 3 << -1 << 0 << false << QStringList{"ocean", "stone", "leaf"};
        QTest::newRow("same-row") << 2 << aisle << 0 << false << QStringList{"pair-left", "pair-right"};
        QTest::newRow("window") << 2 << window << 0 << false << QStringList{"solo", "ocean"};
        QTest::newRow("carriage") << 1 << window << 2 << false << QStringList{"ocean"};
        QTest::newRow("near-rows") << 3 << -1 << 1 << false << QStringList{"solo", "pair-left", "pair-right"};
        QTest::newRow("fallback") << 2 << window << 2 << true << QStringList{"ocean", "stone"};
        QTest::newRow("strict") << 2 << window << 2 << false << QStringList{};
        QTest::newRow("too-many") << 7 << -1 << 0 << true << QStringList{};
        QTest::newRow("zero") << 0 << -1 << 0 << false << QStringList{};
    }

    void preferences()
    {
        QFETCH(int, quantity);
        QFETCH(int, position);
        QFETCH(int, car);
        QFETCH(bool, relax);
        QFETCH(QStringList, expected);
        auto train = run();
        SeatRequest request{0, 3, quantity, {}};
        if (position >= 0)
            request.preference.seatPosition = static_cast<SeatPosition>(position);
        if (car)
            request.preference.preferredCarriage = car;
        request.preference.allowFallback = relax;
        SeatAllocationPlan proposal;
        for (int attempt = 0; attempt < 3; ++attempt) {
            const auto result = Alloc::allocateSeats(train, request, proposal);
            QCOMPARE(result.ok(), !expected.isEmpty());
            QCOMPARE(proposal.selectedSeatIDs, expected);
            QVERIFY(!result.message.isEmpty());
            if (result.ok())
                QCOMPARE(proposal.preferencesMet, !relax);
            for (const auto &seat : std::as_const(train.seats))
                QCOMPARE(seat.occupiedByOrderID, QStringList({"", "", ""}));
            std::reverse(train.seats.begin(), train.seats.end());
        }
    }

    void neverDowngrade()
    {
        auto train = run();
        SeatRequest request{0, 2, 2, {SeatClass::First, {}, {}, true}};
        SeatAllocationPlan proposal;
        QCOMPARE(Alloc::allocateSeats(train, request, proposal).code, Code::InsufficientSeats);
        request.preference.seatClass = SeatClass::Business;
        request.passengerCount = 1;
        QVERIFY(Alloc::allocateSeats(train, request, proposal).ok());
        QCOMPARE(proposal.selectedSeatIDs, QStringList{"business"});
        QVERIFY(proposal.preferencesMet);
    }

    void invalidPhysicalDefinition()
    {
        auto train = run();
        train.seats[1].carriageNumber = train.seats[0].carriageNumber;
        train.seats[1].rowNumber = train.seats[0].rowNumber;
        train.seats[1].seatLabel = train.seats[0].seatLabel;
        int count = -1;
        QCOMPARE(Alloc::countAvailableSeats(train, 0, 3, SeatClass::Second, count).code, Code::InvalidData);
        QCOMPARE(count, -1);
        QVERIFY(!Alloc::initializeInventory(train).ok());
        train = run();
        train.seats[1].seatID = train.seats.first().seatID;
        QCOMPARE(Alloc::initializeInventory(train).code, Code::InvalidID);
    }

    void unknownLayoutNeverClaimsAdjacency()
    {
        auto train = run();
        // 第一组的编号很像，但只有第二组具有明确物理相邻位置。
        train.seats[1].seatID = "01A";
        train.seats[2].seatID = "01B";
        train.seats[1].seatLabel = "左";
        train.seats[2].seatLabel = "右";
        SeatAllocationPlan proposal;
        QVERIFY(Alloc::allocateSeats(train, {0, 3, 2, {}}, proposal).ok());
        QCOMPARE(proposal.selectedSeatIDs, QStringList({"ocean", "stone"}));
    }

    void fallbackPreservesMatchesAndNeverUsesOccupiedSeat()
    {
        auto train = run();
        train.seats[4].occupiedByOrderID[1] = "busy";
        const SeatRequest request{0, 3, 2, {SeatClass::Second, SeatPosition::Window, 2, true}};
        QStringList candidates;
        QVERIFY(Alloc::findAvailableSeats(train, request, candidates).ok());
        QVERIFY(!candidates.contains("stone") && !candidates.contains("first"));
        SeatAllocationPlan proposal;
        QVERIFY(Alloc::allocateSeats(train, request, proposal).ok());
        QCOMPARE(proposal.selectedSeatIDs, QStringList({"ocean", "leaf"}));
        QVERIFY(!proposal.preferencesMet);
    }

    void rejectInconsistentBatch()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        const auto before = matrix(manager);
        const auto first = plan(0, 1, {"solo", "ocean"});
        const auto last = plan(1, 2, {"ocean"});
        QVERIFY(!Alloc::reserveSeats(manager, {first, last}, "group").ok());
        QCOMPARE(matrix(manager), before);
        QVERIFY(Alloc::reserveSeats(manager, {first}, "group").ok());
        const auto reserved = matrix(manager);
        QVERIFY(!Alloc::releaseSeats(manager, {plan(0, 1, {"solo", "leaf"})}, "group").ok());
        QCOMPARE(matrix(manager), reserved);
        QVERIFY(!Alloc::releaseSeats(manager, {plan(0, 2, {"solo"})}, "group").ok());
        QCOMPARE(matrix(manager), reserved);
    }

    void adjacentReuseAndRelease()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        const auto first = plan(0, 1, {"solo"});
        const auto second = plan(1, 3, {"solo"});
        QVERIFY(Alloc::reserveSeats(manager, {first}, "one").ok());
        QVERIFY(Alloc::reserveSeats(manager, {second}, "two").ok());
        QCOMPARE(matrix(manager)[0], QStringList({"one", "two", "two"}));
        const auto before = matrix(manager);
        for (const auto &bad : {plan(0, 2, {"solo"}), plan(0, 3, {"solo"}), plan(2, 3, {"solo"})}) {
            QCOMPARE(Alloc::reserveSeats(manager, {bad}, "three").code, Code::SeatConflict);
            QCOMPARE(matrix(manager), before);
        }
        QVERIFY(!Alloc::releaseSeats(manager, {first, second}, "one").ok());
        QCOMPARE(matrix(manager), before);
        QVERIFY(Alloc::releaseSeats(manager, {first}, "one").ok());
        QVERIFY(!Alloc::releaseSeats(manager, {first}, "one").ok());
        QVERIFY(!Alloc::releaseSeats(manager, {second}, "wrong").ok());
        QCOMPARE(matrix(manager)[0], QStringList({"", "two", "two"}));
    }

    void stalePlanCannotPartiallyCommit()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        const auto snapshot = manager.findTrain("run").value();
        SeatAllocationPlan proposal;
        QVERIFY(Alloc::allocateSeats(snapshot, {0, 3, 2, {}}, proposal).ok());
        const auto other = plan(1, 2, {proposal.selectedSeatIDs.last()});
        QVERIFY(Alloc::reserveSeats(manager, {other}, "other").ok());
        const auto before = matrix(manager);
        QCOMPARE(Alloc::reserveSeats(manager, {proposal}, "ours").code, Code::SeatConflict);
        QCOMPARE(manager.updateTrain(snapshot).code, Code::InUse);
        QCOMPARE(manager.removeTrain("run").code, Code::InUse);
        QCOMPARE(matrix(manager), before);
    }

    void rejectBadPlans()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        const auto before = matrix(manager);
        const auto good = plan(0, 2, {"solo"});
        auto wrongCount = good;
        wrongCount.passengerCount = 2;
        for (const auto &bad : {plan(0, 2, {"solo", "solo"}), plan(0, 2, {"missing"}),
                                plan(0, 2, {"first"}), plan(0, 4, {"solo"}), wrongCount}) {
            QVERIFY(!Alloc::reserveSeats(manager, {bad}, "ord").ok());
            QCOMPARE(matrix(manager), before);
        }
        QVERIFY(!Alloc::reserveSeats(manager, {good}, " ").ok());
        QVERIFY(!Alloc::reserveSeats(manager, {}, "ord").ok());
        QVERIFY(!Alloc::reserveSeats(manager, {good, good}, "ord").ok());
        QCOMPARE(matrix(manager), before);
    }

    void snapshotIsolationAndManagerFailure()
    {
        TrainManager manager;
        QVERIFY(manager.addTrain(run()).ok());
        QVERIFY(manager.addTrain(run("next")).ok());
        const auto before = matrix(manager);
        auto copy = manager.findTrain("run").value();
        copy.seats[0].occupiedByOrderID[0] = "local";
        QCOMPARE(matrix(manager), before);
        const auto one = plan(0, 1, {"solo"});
        const auto two = plan(1, 3, {"ocean"}, "next");
        const auto missing = plan(0, 1, {"solo"}, "absent");
        QCOMPARE(Alloc::reserveSeats(manager, {one, missing}, "order").code, Code::NotFound);
        QCOMPARE(matrix(manager), before);
        QVERIFY(Alloc::reserveSeats(manager, {one, two}, "order").ok());
        const auto reserved = matrix(manager);
        QVERIFY(reserved != before);
        QVERIFY(!Alloc::releaseSeats(manager, {one, missing}, "order").ok());
        QCOMPARE(matrix(manager), reserved);
        QVERIFY(Alloc::releaseSeats(manager, {one, two}, "order").ok());
        QCOMPARE(matrix(manager), before);
    }
};

QTEST_APPLESS_MAIN(SeatAllocatorTest)
#include "test_seatallocator.moc"
