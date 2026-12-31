// 真实业务目录的副本全部位于 QTemporaryDir。
#include "StatisticsFixtures.h"
#include "ui/dialogs/BackupDialog.h"
#include "ui/dialogs/SettingsDialog.h"
#include <QPushButton>
#include <QMessageBox>
#include <QSpinBox>
#include <QtTest>
using namespace sf;
using namespace rail::ui;
class BackupTest:public QObject {
    Q_OBJECT
private slots:
    void rollback() {
        Session s;
        auto original=buy(s.app,path(1,"first"));
        QString archive;
        auto service=s.app.backups();
        QVERIFY(service.create(archive).ok());
        auto before=matrix(s.app.trainManager());
        release(s.app,original);
        RestorePreview p;
        QVERIFY(service.verify(archive,"state.json",p).ok());
        QVERIFY(service.restore(archive,"state.json",p).ok());
        QCOMPARE(before,matrix(s.app.trainManager()));
        QCOMPARE(service.archives().size(),2);
        ApplicationController cold(s.dir.path(),[&]{return s.now;});
        cold.initialize();
        QCOMPARE(before,matrix(cold.trainManager()));
    }
    void damage() {
        Session s;
        buy(s.app,path(1,"first"));
        QString key;
        auto backup=s.app.backups();
        QVERIFY(backup.create(key).ok());
        RestorePreview p;
        QVERIFY(backup.verify(key,"state.json",p).ok());
        QVERIFY(QFile::remove(s.dir.filePath("backup/"+key+"/state.json")));
        QVERIFY(!backup.restore(key,"state.json",p).ok());
        QCOMPARE(s.app.orderCount(),1u);
        QVERIFY(!backup.verify("../..","state.json",p).ok());
    }
    void staleOrIncompatible() {
        Session s;
        buy(s.app,path(1,"first"));
        QString key;
        RestorePreview p;
        auto backup=s.app.backups();
        QVERIFY(backup.create(key).ok());
        QVERIFY(backup.verify(key,"state.json",p).ok());
        buy(s.app,path(2,"later"));
        QVERIFY(!backup.restore(key,"state.json",p).ok());
        QVERIFY(!backup.verify(key,"trains.json",p).ok());
        QCOMPARE(s.app.orderCount(),2u);
    }
    void recoverTrains() {
        Session s;
        QString key;
        RestorePreview p;
        auto backup=s.app.backups();
        QVERIFY(backup.create(key).ok());
        QVERIFY(!backup.verify(key,"state.json",p).ok());
        QVERIFY(QFile::remove(s.dir.filePath("trains.json")));
        QVERIFY(backup.verify(key,"trains.json",p).ok());
        QVERIFY(backup.restore(key,"trains.json",p).ok());
        QVERIFY(s.app.reloadTrains().ok());
        QVERIFY(s.app.trainCount()>0);
    }
    void missingState() {
        Session s;
        buy(s.app,path(1,"first"));
        QVERIFY(QFile::remove(s.dir.filePath("state.json")));
        ApplicationController cold(s.dir.path(),clockNow);
        cold.initialize();
        QVERIFY(!cold.trainStatus().ok());
    }
    void settingsRestore() {
        Session s;
        SettingsDialog dialog({},nullptr,30,s.app.settings());
        dialog.findChild<QSpinBox *>("maxWaitMinutes")->setValue(219);
        dialog.findChild<QSpinBox *>("departureCutoffMinutes")->setValue(17);
        auto settings=s.app.settings();dialog.applyQuerySettings(settings);
        QVERIFY(s.app.saveSettings(settings).ok());
        QString name;
        auto backup=s.app.backups();
        QVERIFY(backup.create(name).ok());
        QVERIFY(s.app.saveSettings({}).ok());
        RestorePreview p;
        QVERIFY(backup.verify(name,"settings.json",p).ok());
        QVERIFY(backup.restore(name,"settings.json",p).ok());
        QCOMPARE(s.app.settings().maxWaitMinutes,219);
        ApplicationController other(s.dir.path(),clockNow);
        other.initialize();
        QCOMPARE(other.settings().departureCutoffMinutes,17);
    }
    void doubleConfirm() {
        Session s;
        buy(s.app,path(1,"first"));
        BackupDialog dialog(s.app);dialog.show();
        auto button=[&](QString id){return dialog.findChild<QPushButton *>(id);};
        button("snapshot")->click();
        buy(s.app,path(2,"second"));
        QVERIFY(!button("restore")->isEnabled());button("verify")->click();
        QVERIFY(button("restore")->isEnabled());
        for (bool confirm:{false,true}) {
            int prompts=0;
            QTimer timer;
            connect(&timer,&QTimer::timeout,&dialog,[&]{
                auto *msg=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                if (msg) msg->button((++prompts==1 || confirm)?QMessageBox::Yes:QMessageBox::No)->click();
            });
            timer.start(10);
            button("restore")->click();
            timer.stop();
            QCOMPARE(prompts,2);
            QCOMPARE(s.app.orderCount(),confirm?1u:2u);
        }
    }
};
QTEST_MAIN(BackupTest)
#include "test_backup.moc"
