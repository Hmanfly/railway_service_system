// 核对真实连续交易、未知值、重复日志及整数边界。
#include "StatisticsFixtures.h"
#include "services/FinancialStatistics.h"
using namespace sf;
class FinanceTest : public QObject {
    Q_OBJECT
private slots:
    void lifecycle()
    {
        Session a;
        auto o=buy(a.app,path(1,"buy",1));
        a.now=a.now.addDays(1);
        o=a.move(o,50,"pay");
        a.now=a.now.addDays(1);
        o=a.move(o,51,"return");
        a.now=a.now.addDays(1);
        release(a.app,o);
        auto s=a.capture();
        s.logs.append(s.logs.first());
        stats::Finance f;
        QVERIFY(stats::financial(s,select(s),f).ok());
        QCOMPARE(f.sales,10000);
        QCOMPARE(f.payments,3000);
        QCOMPARE(f.differences,2000);
        QCOMPARE(f.refunds,11000);
        QCOMPARE(f.direct,10000);
        QCOMPARE(f.changes.orders,1);
        QCOMPARE(f.changes.repeated,1);
        QCOMPARE(*f.changes.meanDifference,500);
        QCOMPARE(f.trends.size(),4);
        QCOMPARE(*f.trends.last().net,-11000);
        QVERIFY(f.balanced && f.net==0);
    }
    void legacy()
    {
        Session a;
        buy(a.app,path(2,"a"));
        auto s=a.capture();
        s.logs.clear();
        s.orders.first().legacyRefund=true;
        s.orders.first().status=OrderStatus::REFUNDED;
        stats::Finance f;
        QVERIFY(stats::financial(s,select(s),f).ok());
        QCOMPARE(f.unknown,20000);
        QCOMPARE(f.missingRefunds,1);
        QVERIFY(!f.net && !f.balanced && !f.trends.first().net);
    }
    void invalidChain()
    {
        Session a;
        a.move(buy(a.app,path(1,"a")),3,"b");
        auto s=a.capture();
        ++s.orders.first().changeHistory.first().previousAmount;
        stats::Selection sel;
        QVERIFY(!sel.index(s).ok());
    }
    void exactAndOverflow()
    {
        Session a;
        buy(a.app,path(1,"a",1));
        auto s=a.capture();
        auto &o=s.orders.first();
        Money m=std::numeric_limits<Money>::max()-10;
        o.totalAmount=o.legs.first().farePerTicket=m;
        stats::Finance f;
        QVERIFY(stats::financial(s,select(s),f).ok());
        QCOMPARE(*f.net,m);
        auto copy=o;
        copy.orderID="copy";
        s.orders.append(copy);
        QVERIFY(!stats::financial(s,select(s),f).ok());
    }
    void equalPrice()
    {
        Session a;
        a.move(buy(a.app,path(2,"x",3)),4,"y");
        auto s=a.capture();
        stats::Finance f;
        QVERIFY(stats::financial(s,select(s),f).ok());
        QCOMPARE(f.sales,30000);
        QCOMPARE(f.changes.even,1);
        QVERIFY(f.balanced);
    }
};
QTEST_GUILESS_MAIN(FinanceTest)
#include "test_financialstatistics.moc"
