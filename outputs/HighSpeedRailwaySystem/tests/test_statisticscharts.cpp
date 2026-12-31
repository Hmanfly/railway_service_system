// 图表离屏验证，利用真实业务快照检验绘制与命中区域。
#include "StatisticsFixtures.h"
#include "ui/widgets/StatisticsChart.h"
#include "ui/StatisticsText.h"
#include <QtTest>
using namespace sf;
using namespace rail::ui;
class ChartTest : public QObject {
    Q_OBJECT
private slots:
    void negativeMoney() {
        QCOMPARE(statText::money(-5),QString("−¥0.05"));
        QCOMPARE(statText::money(LLONG_MIN),QString("−¥92233720368547758.08"));
    }
    void legendAndHover() {
        Session a;
        const auto o=buy(a.app,path(1,"book",1));
        a.now=a.now.addDays(1);
        release(a.app,o);
        StatisticsResult r;
        QVERIFY(StatisticsService::calculate(a.capture(),{},r).ok());
        for (auto type:{StatisticsChart::Trend,StatisticsChart::Waterfall}) {
            StatisticsChart chart(type);
            chart.showFinance(r.finance);
            chart.resize(600,300); chart.show(); chart.grab();
            QMouseEvent e(QEvent::MouseMove,QPointF(467,120),QPointF(467,120),Qt::NoButton,Qt::NoButton,Qt::NoModifier); QApplication::sendEvent(&chart,&e);
            QVERIFY(!chart.toolTip().isEmpty());
            if (type==StatisticsChart::Trend) {
                QVERIFY(chart.toolTip().contains("−¥100.00"));
                QSignalSpy spy(&chart,&StatisticsChart::selected);
                QTest::mouseClick(&chart,Qt::LeftButton,{},QPoint(8,14));
                QCOMPARE(spy.count(),1);
            }
        }
    }
    void intervalClick() {
        Session a;
        StatisticsResult r;
        QVERIFY(StatisticsService::calculate(a.capture(),{},r).ok());
        StatisticsChart chart(StatisticsChart::Heatmap);
        chart.showTrain(r.inventory.runs.first()); chart.grab();
        QSignalSpy spy(&chart,&StatisticsChart::selected);
        QTest::mouseClick(&chart,Qt::LeftButton,{},QPoint(235,97));
        QCOMPARE(spy.value(0).value(0).toInt(),0);
        QCOMPARE(spy.count(),1);
    }
    void emptyCharts() {
        for (int i=0;i<6;++i) {
            StatisticsChart c(StatisticsChart::Kind(i),false);
            QVERIFY(!c.grab().isNull());
        }
    }
};
QTEST_MAIN(ChartTest)
#include "test_statisticscharts.moc"
