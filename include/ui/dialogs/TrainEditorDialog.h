// 编辑器只产生值对象，预览与最终提交均由维护服务负责。
#pragma once
#include "services/TrainAdminTypes.h"
#include <QDialog>
class QLineEdit;
class QDateEdit;
class QTableWidget;
class QComboBox;
class QSpinBox;
class QLabel;
class QVBoxLayout;
namespace rail {class ApplicationController;}
namespace rail::ui {
class PlanStrip;
bool confirmPlan(ApplicationController &app,const AdminRequest &request,QWidget *owner);
class TrainEditorDialog final:public QDialog {
    Q_OBJECT
public:
    TrainEditorDialog(ApplicationController &app,AdminAction action,const Train &source={},QWidget *parent=nullptr,bool locked=false);
private:
    QWidget *stationTab();
    QWidget *seatTab();
    void changeStops(int operation);
    void showStops();
    void renderSeats();
    ServiceResult readSeats(Train &t) const;
    void displaySeats(const QVector<Seat> &seats);
    ServiceResult collect(Train &train) const;
    void submit();
    ApplicationController &m_app;
    AdminAction m_action;
    Train m_source;
    QByteArray m_openedVersion;
    QLineEdit *m_id,*m_number;
    QDateEdit *m_day;
    QTableWidget *m_stops,*m_seats,*m_map;
    QComboBox *m_type;
    QSpinBox *m_car,*m_rows;
    QLabel *m_status,*m_capacity;
    PlanStrip *m_line,*m_formation;
    QDate m_previous;
};
}
