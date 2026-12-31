// 使用实际 Qt 控件和隔离的演示控制器验证换乘查询、选择、空状态与时间轴。
#include "TransferFixtures.h"
#include "infrastructure/ApplicationController.h"
#include "ui/widgets/RouteTimeline.h"
#include "ui/Theme.h"
#include "ui/widgets/JourneyScale.h"
#include "ui/dialogs/TransferSearchDialog.h"
#include "ui/dialogs/TrainSearchDialog.h"
#include "ui/dialogs/SettingsDialog.h"
#include "ui/MainWindow.h"
#include <QApplication>
#include <QComboBox>
#include <QDateEdit>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QLabel>
#include <QTest>

using namespace rail::ui;
using namespace transferFixture;

namespace {
bool capture(QWidget &widget, const QString &name)
{
    QApplication::processEvents();
    const auto path = qEnvironmentVariable("RAIL_CAPTURE_DIR");
    if (path.isEmpty()) return true;
    QTemporaryDir dir(QDir(path).filePath("wait-XXXXXX"));
    if (!dir.isValid()) return false;
    dir.setAutoRemove(false);
    return widget.grab().save(dir.filePath(name + ".png"));
}

} // namespace

class TransferUiTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { theme::install(*qApp); }

    void timeline()
    {
        const auto trains = network({train("1", {"A","B"}, 180), train("2", {"B","D"}, 250)});
        TransferSearchResults data;
        QVERIFY(TransferSearchService(trains,{},clockNow).search(query(), data).ok());
        QCOMPARE(data.routes.size(), 1);
        RouteTimeline timeline(data.routes.first(), true);
        timeline.show();
        QApplication::processEvents();
        auto *timer = timeline.findChild<QTimer *>("routeMotion");
        QVERIFY(timer && timer->isActive());
        auto *scale = timeline.findChild<JourneyScale *>();
        QVERIFY(scale);
        QCOMPARE(scale->fraction(at(180)),0.0);
        QCOMPARE(scale->fraction(at(210)),0.3);
        QCOMPARE(scale->fraction(at(250)),0.7);
        QCOMPARE(scale->fraction(at(280)),1.0);
        QCOMPARE(timeline.findChild<QLabel *>("transferWait")->text(), "站内换乘    ·    等候 40 分");
        QStringList texts;
        for (auto *label : timeline.findChildren<QLabel *>()) texts << label->text();
        QVERIFY(texts.contains("2026-12-21") && texts.contains("2026-12-20"));
        QVERIFY(texts.contains("23:00") && texts.contains("00:10") && texts.contains("00:40"));
        QVERIFY(texts.contains("行驶 30 分"));
        timeline.hide();
        QVERIFY(!timer->isActive());
    }

    void cancellationAndPartial()
    {
        auto app=ApplicationController::courseDemo();
        TransferSearchDialog dialog(app);
        dialog.show();
        auto *submit=dialog.findChild<QPushButton *>("searchRoutes");
        auto *cancel=dialog.findChild<QPushButton *>("cancelSearch");
        submit->click();
        cancel->click();
        auto *empty=dialog.findChild<QLabel *>("routeEmpty");
        QVERIFY(empty->text().contains("已取消"));
        SearchBudget budget;
        budget.searchTimeoutMs=0;
        dialog.setSearchBudget(budget);
        submit->click();
        QTRY_VERIFY(dialog.findChild<QLabel *>("routeSummary")->text().contains("计算限制"));
        QVERIFY(!dialog.findChild<RouteTimeline *>());
        dialog.setSearchBudget({});
        submit->click();
        dialog.findChild<QSpinBox *>("maxTransfers")->setValue(0);
        submit->click();
        QTRY_COMPARE(dialog.findChild<QLabel *>("routeSummary")->text(),"2 条可行路线");
        QVERIFY(!dialog.findChild<QPushButton *>("routeCard2"));
    }

    void demo()
    {
        auto app = ApplicationController::courseDemo();
        const auto revision = app.revision();
        TransferSearchDialog dialog(app);
        dialog.resize(1200, 760);
        dialog.show();
        QApplication::processEvents();
        QTRY_VERIFY(dialog.findChild<QPushButton *>("routeCard0"));
        auto *first = dialog.findChild<QPushButton *>("routeCard0");
        QVERIFY(first && first->isChecked());
        QVERIFY(first->accessibleName().contains("D305"));
        QVERIFY(first->accessibleName().contains("余 8 张"));
        QVERIFY(capture(dialog, "TransferRoutes"));
        auto *people = dialog.findChild<QSpinBox *>("passengerCount");
        people->setValue(2);
        QVERIFY(!dialog.findChild<RouteTimeline *>());
        dialog.findChild<QTimeEdit *>("earliestDeparture")->setTime({21, 0});
        dialog.findChild<QSpinBox *>("maxTransfers")->setValue(1);
        dialog.findChild<QSpinBox *>("minTransferMinutes")->setValue(20);
        dialog.findChild<QPushButton *>("searchRoutes")->click();
        QTRY_VERIFY(dialog.findChild<QPushButton *>("routeCard1"));
        auto *second = dialog.findChild<QPushButton *>("routeCard1");
        QVERIFY(second && second->accessibleName().contains("G815"));
        QTest::mouseClick(second, Qt::LeftButton);
        QVERIFY(second->isChecked());
        QVERIFY(dialog.findChild<QLabel *>("routeTitle")->text().contains("02"));
        QVERIFY(dialog.findChild<QLabel *>("routeFare")->text().contains("2 人合计"));
        QVERIFY(dialog.findChild<QLabel *>("transferWait")->text().contains("2 小时 15 分"));
        QCOMPARE(dialog.findChild<QLabel *>("routeSummary")->text(), "6 条可行路线");
        QVERIFY(dialog.findChild<QLabel *>("routeFare")->text().contains("¥162.00"));
        QCOMPARE(dialog.findChild<QLabel *>("totalWait")->text(), "等候 2 小时 15 分");
        QVERIFY(capture(dialog, "TransferOvernight"));
        QCOMPARE(app.revision(), revision);
        QVERIFY(!dialog.findChild<QPushButton *>("bookSelected"));
        QVERIFY(!dialog.findChild<QPushButton *>("joinWaitlist"));
    }

    void editAndReset()
    {
        auto app = ApplicationController::courseDemo(false);
        TransferSearchDialog dialog(app);
        dialog.show();
        auto *run = dialog.findChild<QPushButton *>("searchRoutes");
        auto *empty = dialog.findChild<QLabel *>("routeEmpty");
        auto *from = dialog.findChild<QComboBox *>("startStation");
        from->setCurrentText("岚城南");
        QVERIFY(empty->isVisible());
        run->click();
        QTRY_VERIFY(empty->text().contains("不同"));
        QVERIFY(capture(dialog, "TransferError"));
        from->setCurrentText("星川");
        dialog.findChild<QDateEdit *>("serviceDate")->setDate({2026,12,22});
        dialog.findChild<QComboBox *>("seatClass")->setCurrentIndex(1);
        dialog.findChild<QSpinBox *>("passengerCount")->setValue(99);
        run->click();
        QTRY_VERIFY(empty->text().contains("没有符合"));
        QVERIFY(!dialog.findChild<QPushButton *>("routeCard0"));
        QVERIFY(capture(dialog, "TransferEmpty"));
        dialog.findChild<QSpinBox *>("passengerCount")->setValue(1);
        run->click();
        QTRY_VERIFY(empty->isHidden());
        QVERIFY(dialog.findChild<QLabel *>("routeFare")->text().contains("一等座"));
        QVERIFY(!dialog.findChild<QTimer *>("routeMotion"));
    }

    void sortAndFocus()
    {
        auto app = ApplicationController::courseDemo(false);
        TransferSearchDialog dialog(app);
        dialog.show();
        QApplication::processEvents();
        QVERIFY(dialog.findChild<QComboBox *>("startStation")->hasFocus());
        auto *sort = dialog.findChild<QComboBox *>("routeSort");
        QCOMPARE(sort->count(), 4);
        sort->setCurrentIndex(1);
        QTRY_VERIFY(dialog.findChild<RouteTimeline *>());
        QVERIFY(dialog.findChild<QPushButton *>("routeCard0")->accessibleName().contains("G701"));
        sort->setCurrentIndex(3);
        QTRY_VERIFY(dialog.findChild<RouteTimeline *>());
        QVERIFY(dialog.findChild<QPushButton *>("routeCard1")->accessibleName().contains("直达"));
        auto *choice = dialog.findChild<QPushButton *>("routeCard2");
        choice->setFocus();
        QTest::keyClick(choice, Qt::Key_Space);
        QVERIFY(choice->isChecked());
        QVERIFY(dialog.findChild<QLabel *>("transferWait"));
        QVERIFY(!dialog.findChild<QTimer *>("routeMotion"));
    }

    void resize_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("compact") << QSize(960,580);
        QTest::newRow("standard") << QSize(1200,760);
        QTest::newRow("large") << QSize(1440,900);
    }
    void resize()
    {
        QFETCH(QSize, size);
        auto app = ApplicationController::courseDemo(false);
        TransferSearchDialog dialog(app);
        dialog.resize(size);
        dialog.show();
        QApplication::processEvents();
        QTRY_VERIFY(dialog.findChild<RouteTimeline *>());
        dialog.findChild<QPushButton *>("routeCard2")->click();
        QApplication::processEvents();
        QVERIFY(capture(dialog, "Transfer" + QString::number(size.width())));
        QCOMPARE(dialog.size(),size);
        auto *timeline = dialog.findChild<RouteTimeline *>();
        QVERIFY(timeline);
        for (auto *label : timeline->findChildren<QLabel *>()) {
            QVERIFY2(label->width() >= label->minimumSizeHint().width(), qPrintable(label->text()));
            QVERIFY(timeline->rect().contains(QRect(label->mapTo(timeline,QPoint()),label->size())));
        }
        auto *panel = dialog.findChild<QScrollArea *>("timelineScroll");
        QVERIFY(panel->geometry().width() > 400);
        if (size.width() >= 1200) QCOMPARE(panel->verticalScrollBar()->maximum(),0);
    }

    void multiLegScroll()
    {
        QTemporaryDir dir;
        const QString longStop = "用于验证缩放后仍然可以完整阅读的长站名";
        const QVector<Train> trains{train("1",{"A",longStop},160), train("2",{longStop,"C"},210),
                                    train("3",{"C","D"},285)};
        QVERIFY(JsonDataStore(dir.path()).saveTrains(trains).ok());
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        TransferSearchDialog dialog(app);
        dialog.resize(960,580);
        dialog.show();
        dialog.findChild<QComboBox *>("endStation")->setCurrentText("D");
        dialog.findChild<QPushButton *>("searchRoutes")->click();
        QApplication::processEvents();
        QTRY_VERIFY(dialog.findChild<RouteTimeline *>());
        auto *timeline = dialog.findChild<QScrollArea *>("timelineScroll");
        QCOMPARE(timeline->findChildren<QLabel *>("transferWait").size(),2);
        QVERIFY(timeline->verticalScrollBar()->maximum() > 0);
        QTRY_VERIFY(dialog.findChild<QScrollArea *>("routeChoices")->horizontalScrollBar()->maximum() > 0);
        QTRY_VERIFY(dialog.findChild<RouteTimeline *>());
        QVERIFY(dialog.findChild<QPushButton *>("routeCard0")->accessibleName().contains(longStop));
        QCOMPARE(timeline->findChild<QLabel *>("totalWait")->text(), "等候 1 小时 5 分");
    }

    void directEntry()
    {
        auto app = ApplicationController::courseDemo();
        TrainSearchDialog search(app);
        search.findChild<QSpinBox *>("passengerCount")->setValue(2);
        search.findChild<QComboBox *>("endStation")->setCurrentText("松湖");
        QTimer::singleShot(0, &search, [&] {
            auto *dialog = search.findChild<TransferSearchDialog *>();
            QVERIFY(dialog);
            auto close = qScopeGuard([dialog] { dialog->reject(); });
            QCOMPARE(dialog->findChild<QSpinBox *>("passengerCount")->value(),2);
            QCOMPARE(dialog->findChild<QComboBox *>("endStation")->currentText(),"松湖");
        });
        search.findChild<QPushButton *>("openTransfers")->click();
    }

    void sidebarAndSettings()
    {
        QTemporaryDir dir;
        ApplicationController app(dir.path(),clockNow);
        app.initialize();
        MainWindow window(app);
        auto *entry = window.findChild<QPushButton *>("transferEntry");
        QVERIFY(entry && !entry->isEnabled());
        QVERIFY(JsonDataStore(dir.path()).saveTrains({train("1",{"A","D"},0),train("2",{"A","D"},10)}).ok());
        app.initialize();
        MainWindow loaded(app);
        loaded.show();
        QTimer::singleShot(0, &loaded, [&] {
            auto *settings = loaded.findChild<SettingsDialog *>();
            QVERIFY(settings);
            settings->findChild<QSpinBox *>("maxSearchResults")->setValue(1);
            settings->findChild<QSpinBox *>("maxTransfers")->setValue(0);
            settings->findChild<QSpinBox *>("minTransferMinutes")->setValue(40);
            settings->findChild<QPushButton *>("applySettings")->click();
        });
        loaded.findChild<QPushButton *>("settingsEntry")->click();
        QTimer::singleShot(0, &loaded, [&] {
            auto *dialog = loaded.findChild<TransferSearchDialog *>();
            QVERIFY(dialog);
            auto close = qScopeGuard([dialog] { dialog->reject(); });
            QCOMPARE(dialog->findChild<QSpinBox *>("maxTransfers")->value(),0);
            QCOMPARE(dialog->findChild<QSpinBox *>("minTransferMinutes")->value(),40);
            QTRY_COMPARE(dialog->findChild<QLabel *>("routeSummary")->text(),"2 条可行路线，排序后显示前 1 条");
            QVERIFY(!dialog->findChild<QPushButton *>("routeCard1"));
        });
        entry = loaded.findChild<QPushButton *>("transferEntry");
        QVERIFY(entry->isEnabled());
        entry->click();
        ApplicationController restart(dir.path());
        restart.initialize();
        QCOMPARE(restart.settings().maxTransfers,0);
        QCOMPARE(restart.settings().minTransferMinutes,40);
        QVERIFY(!QFileInfo::exists(dir.filePath("state.json")));
    }
};
QTEST_MAIN(TransferUiTest)
#include "test_transferui.moc"
