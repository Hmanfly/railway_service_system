// 以所选直达车次为首段，用户可手工指定后续区间和偏好。界面不做路径搜索和试分配。
#pragma once
#include "services/WaitlistService.h"
#include "services/TrainSearchTypes.h"
#include <QDialog>

class QVBoxLayout;
class QComboBox;
class QDateEdit;
class QLineEdit;
class QLabel;
class QTableWidget;
class QPushButton;
namespace rail { class ApplicationController; }
namespace rail::ui {
class WaitRequestDialog final : public QDialog {
    Q_OBJECT
public:
    WaitRequestDialog(ApplicationController &app, const TrainSearchResult &first, SeatClass type,
                      int count, QWidget *parent = nullptr, const TransferRoute *route = nullptr);
    WaitRequestDialog(ApplicationController &app, const TransferRoute &route, QWidget *parent = nullptr);
    QString waitID() const { return m_preview.waitID; }
private:
    void addLeg(const TrainSearchResult &leg, SeatClass type);
    void setupContinuation(QVBoxLayout *root);
    void setupContacts(QVBoxLayout *root);
    void options();
    void invalidate();
    void submit();
    BookingRequest input() const;
    ApplicationController &m_app;
    int m_count;
    QString m_key;
    QVector<TrainSearchResult> m_legs, m_choices;
    std::optional<TransferRoute> m_route;
    WaitOrder m_preview;
    QTableWidget *m_rows;
    QComboBox *m_to, *m_class, *m_next;
    QDateEdit *m_date;
    QLineEdit *m_names, *m_phone;
    QLabel *m_message;
    QPushButton *m_send;
};
} // namespace rail::ui
