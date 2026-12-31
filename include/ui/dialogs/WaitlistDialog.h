// 候补中心。业务变化由控制器通知，1 秒刷新只负责显示。
#pragma once
#include "models/WaitOrder.h"
#include <QDialog>
#include "services/PassengerLookup.h"
class QVBoxLayout;
class QLabel;
class QPushButton;
class QTableWidget;
class QLineEdit;
class QScrollArea;
namespace rail { class ApplicationController; }
namespace rail::ui {
class WaitQueueStrip;
class WaitlistDialog final : public QDialog {
    Q_OBJECT
public:
    explicit WaitlistDialog(ApplicationController &app, QWidget *parent = nullptr, const QString &focus = {},
                            std::optional<PassengerLookup> passenger = {});
private:
    const std::optional<PassengerLookup> m_passenger;
    qint64 m_displayRevision=-1;
    void refresh(const QString &focus = {});
    void setupQueue(QVBoxLayout *root);
    void tick();
    void details();
    void cancel();
    void viewOrder();
    void showScan(const QString &step);
    ApplicationController &m_app;
    WaitQueueStrip *m_strip;
    QTableWidget *m_table;
    QScrollArea *m_scroll;
    QLabel *m_summary, *m_trace, *m_timer = nullptr;
    QLineEdit *m_phone;
    QPushButton *m_cancel, *m_view;
    QVector<WaitOrder> m_rows;
    QString m_selected;
    qint64 m_played = 0;
};
} // namespace rail::ui
