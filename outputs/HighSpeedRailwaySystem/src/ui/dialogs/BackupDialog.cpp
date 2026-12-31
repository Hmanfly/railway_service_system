// 只有验证过当前选项后才启用恢复，二次确认期间不持有文件锁。
#include "ui/dialogs/BackupDialog.h"
#include "ui/Theme.h"
#include "infrastructure/ApplicationController.h"
#include <QComboBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace rail::ui {
BackupDialog::BackupDialog(ApplicationController &app,QWidget *parent):QDialog(parent)
{
    setWindowTitle("数据与恢复");resize(840,545);
    auto *root=new QVBoxLayout(this);
    root->setContentsMargins(22,22,22,22);
    auto *head=new QHBoxLayout;
    root->addLayout(head);
    head->addWidget(theme::label("本地数据    /    备份与恢复","heading"));
    head->addStretch();
    auto *save=new QPushButton("手动备份");
    save->setObjectName("snapshot");head->addWidget(save);
    auto *info=theme::label({},"secondary");
    info->setTextFormat(Qt::PlainText);info->setWordWrap(true);info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(info);
    root->addWidget(theme::label("手动快照    ·    文件名时间为 UTC，恢复仅替换所选文件","caption"));
    auto *controls=new QHBoxLayout;
    root->addLayout(controls);
    auto *list=new QComboBox,*file=new QComboBox;
    list->setObjectName("archives");file->addItems({"state.json","trains.json","settings.json"});
    controls->addWidget(list,1);controls->addWidget(file);
    auto *verify=new QPushButton("校验备份"),*restore=new QPushButton("恢复所选文件");
    verify->setObjectName("verify");restore->setObjectName("restore");
    controls->addWidget(verify);
    auto *message=theme::label({},"secondary");
    message->setWordWrap(true);message->setTextFormat(Qt::PlainText);
    root->addWidget(message,1);
    restore->setProperty("role","primary");
    root->addWidget(restore,0,Qt::AlignRight);
    auto reset=[=]{
        restore->setEnabled(false);verify->setEnabled(list->count()>0);
        message->setText(list->count()?"请先校验备份，核对版本及影响。":"尚无可选手动快照。自动上一版文件保留在 backup 目录。");
    };
    auto reload=[=,&app]{
        info->setText(app.backups().status());list->clear();list->addItems(app.backups().archives());reset();
    };
    connect(list,&QComboBox::currentIndexChanged,this,reset);
    connect(file,&QComboBox::currentIndexChanged,this,reset);
    connect(save,&QPushButton::clicked,this,[=,&app]{
        QString name;
        auto s=app.backups().create(name);reload();message->setText(s.message);
    });
    connect(verify,&QPushButton::clicked,this,[=,&app]{
        RestorePreview preview;
        auto s=app.backups().verify(list->currentText(),file->currentText(),preview);
        message->setText(s.message);
        restore->setProperty("token",preview.token);
        restore->setEnabled(s.ok());
    });
    connect(restore,&QPushButton::clicked,this,[=,&app]{
        RestorePreview confirmed{message->text(),restore->property("token").toByteArray()};
        if (QMessageBox::warning(this,"恢复影响",confirmed.summary+"\n继续？",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        if (QMessageBox::question(this,"再次确认","将覆盖 "+file->currentText()+"。确认已核对并恢复？",
                                 QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        auto s=app.backups().restore(list->currentText(),file->currentText(),confirmed);
        reload();message->setText(s.message);
    });
    reload();
}
}
