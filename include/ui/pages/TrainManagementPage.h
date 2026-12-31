// 维护页不保存管理器指针或链表节点，只显示运行实例快照。
#pragma once
#include "services/TrainAdminTypes.h"
#include <QDialog>
class QTableWidget;
class QLabel;
class QLineEdit;
class QDateEdit;
class QCheckBox;
class QComboBox;
class QPushButton;
namespace rail {class ApplicationController;}
namespace rail::ui {
class TrainManagementPage final:public QDialog {
    Q_OBJECT
public:
    explicit TrainManagementPage(ApplicationController &app,QWidget *parent=nullptr);
private:
    void refresh();
    void select();
    void inspect(AdminAction action,bool locked=false);
    void importFile();
    void exportFile();
    void journal();
    ApplicationController &m_app;
    QVector<Train> m_runs;
    ReferenceIndex m_refs;
    QTableWidget *m_grid;
    QLabel *m_focus,*m_summary,*m_reason,*m_status;
    QLineEdit *m_id,*m_number,*m_from,*m_to;
    QDateEdit *m_day;
    QCheckBox *m_limit;
    QComboBox *m_scope;
    QPushButton *m_edit,*m_copy,*m_delete,*m_open;
};
}
