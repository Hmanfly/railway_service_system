// 金额由订单价格提供，覆盖 qint64 边界和两种拒付。
#include "services/ChangeService.h"
#include "services/OrderRules.h"
#include <QTest>
using namespace rail;
class SettlementTest : public QObject {
    Q_OBJECT
private slots:
    void difference_data()
    {
        QTest::addColumn<Money>("a");
        QTest::addColumn<Money>("b");
        const Money max=std::numeric_limits<Money>::max();
        QTest::newRow("pay")<<Money(10000)<<Money(13000);
        QTest::newRow("refund")<<Money(13000)<<Money(11000);
        QTest::newRow("even")<<max<<max;
        QTest::newRow("precision")<<max<<Money(max-1);
        QTest::newRow("largest")<<Money(1)<<max;
    }
    void difference()
    {
        QFETCH(Money,a);
        QFETCH(Money,b);
        SettlementResult r;
        QVERIFY(ChangeService::calculatePriceDifference(a,b,r).ok());
        QCOMPARE(r.additionalPayment,qMax<Money>(0,b-a));
        QCOMPARE(r.additionalRefund,qMax<Money>(0,a-b));
        QCOMPARE(ChangeService::settle(r,[](const auto &){return false;}).ok(),a==b);
        QVERIFY(ChangeService::settle(r).ok());
    }
    void overflow()
    {
        Money total=0;
        SettlementResult r;
        QVERIFY(!ChangeService::calculatePriceDifference(0,1,r).ok());
        OrderLeg leg;
        leg.farePerTicket=std::numeric_limits<Money>::max()/2+1;
        QVERIFY(!orders::totalPrice({leg},2,total).ok());
        QVERIFY(!orders::totalPrice({leg,leg},1,total).ok());
    }
};
QTEST_APPLESS_MAIN(SettlementTest)
#include "test_changesettlement.moc"
