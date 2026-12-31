// 数据恢复独立确认窗口。
#pragma once
#include <QDialog>
namespace rail {class ApplicationController;}
namespace rail::ui {
class BackupDialog final:public QDialog {
    Q_OBJECT
public:
    explicit BackupDialog(ApplicationController &,QWidget *parent=nullptr);
};
}
