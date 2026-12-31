// 按运行日期、车次和上下车站浏览真实库存，复用购票和候补窗口。
#pragma once
#include <QDialog>

class QTimer;
class QComboBox;
class QSpinBox;
class QLabel;
class QPushButton;
class QVBoxLayout;
namespace rail { class ApplicationController; struct TransferRoute; }
namespace rail::ui {
class SeatInventoryDialog;
class SeatBoard final : public QDialog {
    Q_OBJECT
public:
    explicit SeatBoard(ApplicationController &app, QWidget *parent = nullptr);
private:
    void reload();
    void populateRuns();
    void showRun();
    bool quote(TransferRoute &route);
    void submit(bool wait);
    ApplicationController &m_app;
    QComboBox *m_day, *m_run;
    QSpinBox *m_count;
    QLabel *m_amount;
    QPushButton *m_buy, *m_wait;
    QVBoxLayout *m_body;
    QTimer *m_cutoff;
    SeatInventoryDialog *m_view = nullptr;
};
} // namespace rail::ui
