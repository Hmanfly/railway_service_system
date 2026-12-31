// 控制栏生成查询，结果只在同一代任务且修订仍一致时显示。
#pragma once
#include "services/StatisticsTypes.h"
#include <QDialog>
class QComboBox;
class QDateEdit;
class QVBoxLayout;
class QTabWidget;
class QLabel;
namespace rail { class ApplicationController; }
namespace rail::ui {
class StatisticsPage final : public QDialog {
    Q_OBJECT
public:
    explicit StatisticsPage(ApplicationController &app,QWidget *parent=nullptr);
    void refresh();
private:
    void populateRuns();
    void controls(QVBoxLayout *layout);
    StatisticsQuery query() const;
    void publish(StatisticsResult result);
    void exportReport();
    ApplicationController &m_app;
    qint64 m_revision=-1;
    quint64 m_generation=0;
    QDate m_day;
    StatisticsResult m_result;
    QComboBox *m_range,*m_basis,*m_group,*m_run,*m_class,*m_status,*m_source,*m_journey,*m_wait,*m_kind;
    QDateEdit *m_from,*m_to;
    QLabel *m_note;
    QPushButton *m_export;
    QVBoxLayout *m_layout;
    QWidget *m_body=nullptr;
    int m_tab=0;
};
}
