// 对话框在临时课程目录运行。用真实点击经过预览和确认。
#include <QLabel>
#include "ui/dialogs/OperationLogsDialog.h"
#include <QDateTimeEdit>
#include <QCheckBox>
#include "StatisticsFixtures.h"
#include "ui/Theme.h"
#include "ui/MainWindow.h"
#include "ui/pages/StatisticsPage.h"
#include "ui/dialogs/TrainSearchDialog.h"
#include "ui/dialogs/BookingDialog.h"
#include <QComboBox>
#include "ui/pages/TrainManagementPage.h"
#include "ui/dialogs/TrainEditorDialog.h"
#include <QDateEdit>
#include <QLineEdit>
#include <QTableWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QtTest>
using namespace sf;
using namespace rail::ui;
class AdminUi:public QObject {
    Q_OBJECT
private slots:
    void initTestCase(){theme::install(*qApp);}
    void protectionAndFiltering() {
        auto app=ApplicationController::courseDemo(false);
        TrainManagementPage page(app);
        page.resize(960,580);page.show();QCoreApplication::processEvents();
        auto *filter=page.findChild<QLineEdit *>("filterID");
        auto *grid=page.findChild<QTableWidget *>("plans");
        filter->setText("DEMO-N1");
        QCOMPARE(grid->rowCount(),1);
        QVERIFY(!page.findChild<QPushButton *>("removePlan")->isEnabled());
        QVERIFY(page.findChild<QPushButton *>("copyPlan")->isEnabled());
        filter->setText("noSuchRun");QCOMPARE(grid->rowCount(),0);
        QVERIFY(!page.findChild<QPushButton *>("copyPlan")->isEnabled());
        QVERIFY(page.width()<=960);
    }
    void stopAndCarriage() {
        auto app=ApplicationController::courseDemo(false);
        TrainEditorDialog editor(app,AdminAction::Copy,*app.trainManager().findTrain("DEMO-N1"));
        auto *stops=editor.findChild<QTableWidget *>("stopData");
        auto rows=stops->rowCount();
        editor.findChild<QPushButton *>("stop0")->click();
        QCOMPARE(stops->rowCount(),rows+1);
        editor.findChild<QPushButton *>("reviewPlan")->click();
        QVERIFY(!editor.findChild<QLabel *>("validation")->text().isEmpty());
        editor.findChild<QTabWidget *>("editorTabs")->setCurrentIndex(1);
        auto *seats=editor.findChild<QTableWidget *>("seats");
        auto n=seats->rowCount();
        editor.findChild<QSpinBox *>("carriage")->setValue(99);
        editor.findChild<QPushButton *>("generate")->click();
        QCOMPARE(seats->rowCount(),n+5);
        QVERIFY(editor.findChild<QTableWidget *>("layout")->rowCount()>0);
    }
    void tabFeedback() {
        for (bool animate:{true,false}) {
            auto app=ApplicationController::courseDemo(animate);
            TrainEditorDialog dialog(app,AdminAction::Copy,*app.trainManager().findTrain("DEMO-N1"));
            dialog.resize(960,580);dialog.show();
            auto *tabs=dialog.findChild<QTabWidget *>("editorTabs");
            tabs->setCurrentIndex(1);
            auto *page=tabs->currentWidget();
            QCOMPARE(page->graphicsEffect()!=nullptr,animate);
            QTRY_VERIFY(!page->graphicsEffect());
            QCOMPARE(app.trainCount(),9u);
        }
    }
    void overview() {
        auto app=ApplicationController::statisticsDemo(false);
        MainWindow window(app);
        window.showMaximized();QCoreApplication::processEvents();
        auto *toggle=window.findChild<QPushButton *>("activity");
        QVERIFY(toggle->isVisible());
        QTest::keyClick(toggle,Qt::Key_Space);
        QTRY_VERIFY(window.findChild<QWidget *>("trend")->isVisible());
        QVERIFY(!window.findChild<QObject *>("chartFade"));
        toggle->click();
        QVERIFY(!toggle->isChecked());

        // 经营演示比普通课程模式晚一天，购买页必须与所处会话的成交时钟一致。
        const auto query = app.suggestedQuery();
        QVector<TrainSearchResult> results;
        QVERIFY(app.search(query, TrainSortMode::DepartureTime, results).ok());
        QVERIFY(!results.isEmpty());
        const auto &trip = results.first();
        SeatInventoryView inventory;
        QVERIFY(app.inventory(trip.runID, trip.fromIndex, trip.toIndex, query.seatClass, inventory).ok());
        BookingDialog dialog(app, trip, query.passengerCount, inventory);
        auto *context = dialog.findChild<QLabel *>("bookingContext");
        QVERIFY(context && context->text().contains(app.now().date().toString(Qt::ISODate)));
    }
    void navRefresh() {
        Session s;
        MainWindow window(s.app);
        window.show();
        for (auto size:{QSize(960,580),QSize(1200,760),QSize(1440,900)}) {
            window.resize(size);QCoreApplication::processEvents();QCOMPARE(window.size(),size);
        }
        for (auto name:{"train","search","transfer","orders","wait","chart","log","settings"})
            QVERIFY(window.findChild<QPushButton *>(QString(name)+"Entry")->isEnabled());
        ApplicationController other(s.dir.path(),clockNow);
        other.initialize();
        StatisticsPage page(s.app);
        TrainSearchDialog search(s.app);
        auto t=train("888",{"Added","D"},180);
        AdminRequest r{AdminAction::Create,{}, {t}};
        AdminPreview p;
        QVERIFY(s.app.admin().preview(r,p).ok());
        QVERIFY(s.app.admin().commit(r,p).ok());
        QVERIFY(page.findChild<QComboBox *>("run")->findData(t.runID)>0);
        QVERIFY(search.findChild<QComboBox *>("startStation")->findText("Added")>=0);
        StatisticsSnapshot snapshot;
        QVERIFY(!other.statisticsSnapshot(snapshot).ok());
        QVERIFY(other.reloadTrains().ok());
        QVERIFY(other.statisticsSnapshot(snapshot).ok());
    }
    void logProjection() {
        Session s;
        auto o=buy(s.app,path(1,"first"));
        QFile file(s.dir.filePath("operation_logs.jsonl"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        auto before=file.readAll();
        QVERIFY(before.contains(o.orderID.toUtf8()));
        QVERIFY(!before.contains(o.phoneNumber.toUtf8()));
        release(s.app,o);
        file.seek(0);
        auto next=file.readAll();
        QVERIFY(next.startsWith(before));QVERIFY(next.size()>before.size());
        QVERIFY(s.app.syncJournal().ok());
        QCOMPARE(file.size(),next.size());
        OperationLogsDialog logs(s.app);
        auto *grid=logs.findChild<QTableWidget *>("logRows");
        QVERIFY(grid->rowCount()>0);
        logs.findChild<QDateTimeEdit *>()->setDateTime(s.now.addDays(1));
        logs.findChild<QCheckBox *>("limitLogs")->click();
        QCOMPARE(grid->rowCount(),0);
    }
    void copyConfirm() {
        auto app=ApplicationController::courseDemo(false);
        TrainEditorDialog editor(app,AdminAction::Copy,*app.trainManager().findTrain("DEMO-N1"));
        auto day=editor.findChild<QDateEdit *>("serviceDate");day->setDate(day->date().addDays(7));
        auto id=editor.findChild<QLineEdit *>("runID")->text();
        QTimer::singleShot(0,&editor,[&]{
            auto *dlg=qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dlg) return;
            auto *save=dlg->findChild<QPushButton *>("commitPlan");
            if (save && save->isEnabled()) save->click();
            if (dlg->isVisible()) dlg->reject();
        });
        editor.findChild<QPushButton *>("reviewPlan")->click();
        auto result=app.trainManager().findTrain(id);
        QVERIFY(result);QCOMPARE(result->serviceDate,day->date());QVERIFY(!SeatAllocator::hasReservations(*result));
    }
};
QTEST_MAIN(AdminUi)
#include "test_adminui.moc"
