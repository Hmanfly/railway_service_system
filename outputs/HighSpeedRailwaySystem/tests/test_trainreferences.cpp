// 使用持久化业务流程取得引用，确保单段、多段及终态均纳入保护。
#include "services/BookingTransactionService.h"
#include "StatisticsFixtures.h"
#include "services/TrainAdminTypes.h"
using namespace sf;
class ReferenceTest:public QObject {
    Q_OBJECT
private slots:
    void lifecycle() {
        Session a;
        auto o=buy(a.app,path(2,"multi",6));
        auto w=join(a.app,path(2,"waiting",2));
        auto get=[&] {
            BookingState state;
            auto s=BookingTransactionService(state,StateDataStore(a.dir.path())).restore();
            if (!s.ok()) qFatal("%s",qPrintable(s.message));
            return trainReferences(state);
        };
        auto refs=get();
        QVERIFY(refs.value("50").canDelete());
        QCOMPARE(refs.value("21").activeOrderCount,1);
        QCOMPARE(refs.value("20").waitingWaitOrderCount,1);
        QVERIFY(a.app.waitlist().cancelWaitOrder(w.waitID,w.phoneNumber).ok());
        release(a.app,o);
        refs=get();
        QCOMPARE(refs.value("20").historicalWaitOrderCount,1);
        QCOMPARE(refs.value("21").historicalOrderCount,1);
        QCOMPARE(refs.value("20").pendingInventoryEventCount,1);
        QVERIFY(!refs.value("21").canEdit());
    }
    void oldJourney() {
        Session a;
        a.move(buy(a.app,path(1,"buy")),50,"move");
        BookingState state;
        QVERIFY(BookingTransactionService(state,StateDataStore(a.dir.path())).restore().ok());
        auto refs=trainReferences(state);
        QCOMPARE(refs.value("10").changeHistoryReferenceCount,1);
        QCOMPARE(refs.value("50").changeHistoryReferenceCount,1);
        QCOMPARE(refs.value("50").activeOrderCount,1);
        QVERIFY(!refs.value("10").canDelete());
    }
};
QTEST_GUILESS_MAIN(ReferenceTest)
#include "test_trainreferences.moc"
