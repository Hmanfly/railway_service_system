// 只读审计视图，筛选与排序交给控制器。
#pragma once
#include "models/OperationLogRecord.h"
#include <QDialog>
class QComboBox;
class QDateTimeEdit;
class QCheckBox;
class QLineEdit;
class QTableWidget;
class QLabel;
namespace rail { class ApplicationController; }
namespace rail::ui {
class OperationLogsDialog final : public QDialog {
    Q_OBJECT
public:
    explicit OperationLogsDialog(ApplicationController &app, QWidget *parent = nullptr);
private:
    qint64 m_displayRevision=-1;
    void refresh();
    void details();
    ApplicationController &m_app;
    QComboBox *m_type, *m_sort;
    QLineEdit *m_key;
    QCheckBox *m_range;
    QDateTimeEdit *m_from,*m_to;
    QTableWidget *m_table;
    QLabel *m_detail;
    QVector<OperationLogRecord> m_records;
};
} // namespace rail::ui
