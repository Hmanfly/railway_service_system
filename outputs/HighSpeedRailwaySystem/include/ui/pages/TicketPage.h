// 直达与中转共用查询表单，结果只在当前查询有效时显示。
#pragma once
#include <QWidget>

class QComboBox;
class QDateEdit;
class QSpinBox;
class QVBoxLayout;
class QPushButton;
class QLabel;
namespace rail { class ApplicationController; }
namespace rail::ui {
class Banner;
class TicketPage final : public QWidget {
    Q_OBJECT
public:
    explicit TicketPage(ApplicationController &app);
    void showHome();
    void showTickets();
    bool atHome() const;
    void revealCurrent();
signals:
    void viewChanged();
private:
    QPushButton *swapButton();
    void resetResults();
    void resizeEvent(QResizeEvent *event) override;
    void search();
    void reloadStations();
    ApplicationController &m_app;
    QVBoxLayout *m_layout;
    QComboBox *m_from, *m_to, *m_class;
    QDateEdit *m_day;
    QSpinBox *m_count;
    QPushButton *m_transfer, *m_submit;
    Banner *m_banner;
    QWidget *m_results = nullptr;
    QLabel *m_hint;
};
}
