// 首页容器。尚未接入业务时以明确的缺失值展示概览。
#pragma once

#include <QWidget>
#include <QDate>
class QLabel;
class QScrollArea;
class QPushButton;
namespace rail { class ApplicationController; }

namespace rail::ui {

class DashboardPage final : public QWidget {
    Q_OBJECT

public:
    explicit DashboardPage(QWidget *parent = nullptr);

    void refresh(ApplicationController &app,bool force=false);

private:
    void activity(ApplicationController &);
    QScrollArea *m_activity;
    QPushButton *m_show;
    QWidget *m_banner;
    qint64 m_revision=-1;
    QDate m_day;
    QLabel *m_overview;
    QList<QLabel *> m_values;
signals:
    void informationRequested();
};

} // namespace rail::ui
