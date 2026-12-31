// 直达查询对话框只组装条件、提交查询、显示结果，不读取文件或计算票价。
#pragma once

#include "services/TrainSearchTypes.h"

#include <QDialog>
#include <QVector>

class QCheckBox;
class QComboBox;
class QPushButton;
class QSpinBox;
class QDateEdit;
class QLabel;
class QTableWidget;

namespace rail { class ApplicationController; }

namespace rail::ui {

class TrainSearchDialog final : public QDialog {
    Q_OBJECT
    bool m_passenger = false;

public:
    void showPassengerResults(const TrainSearchQuery &initial);
    explicit TrainSearchDialog(ApplicationController &controller, QWidget *parent = nullptr);
    explicit TrainSearchDialog(const ApplicationController &controller, QWidget *parent = nullptr);

    void useSeatMap(const TrainSearchQuery &initial);
signals:
    void transferRequested(const rail::TrainSearchQuery &initial);
private:
    bool m_seatMap = false;
    qint64 m_displayRevision=-1;
    void configureInputs();
    void book();
    void joinWaitlist();
    void notice();
    void updateActions();
    void configureTable();
    void search();
    void showInventory();
    void displayRow(int row, const TrainSearchResult &result);

    const ApplicationController &m_controller;
    QComboBox *m_from;
    QComboBox *m_to;
    QDateEdit *m_date;
    QComboBox *m_seatClass;
    QComboBox *m_sort;
    QTableWidget *m_table;
    QLabel *m_summary;
    QSpinBox *m_people;
    QCheckBox *m_timetable;
    QPushButton *m_inventory;
    QPushButton *m_book;
    QPushButton *m_orders;
    QPushButton *m_join;
    QPushButton *m_queue;
    QPushButton *m_logs;
    QLabel *m_notice;
    ApplicationController *m_writer = nullptr;
    QVector<TrainSearchResult> m_results;
};

} // namespace rail::ui
