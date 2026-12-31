// 订单浏览器，列表与时间线共用服务返回的只读订单快照。
#pragma once
#include "services/BookingService.h"
#include <QDialog>
#include "services/PassengerLookup.h"

class QPushButton;
class QTimer;
class QLineEdit;
class QComboBox;
class QTableWidget;
class QScrollArea;
class QLabel;
class QVBoxLayout;
namespace rail { class ApplicationController; }
namespace rail::ui {
class OrdersDialog final : public QDialog {
    Q_OBJECT
public:
    explicit OrdersDialog(ApplicationController &controller, QWidget *parent = nullptr,
                            std::optional<PassengerLookup> passenger = {});
    void selectOrder(const QString &id);
private:
    const std::optional<PassengerLookup> m_passenger;
    qint64 m_displayRevision=-1;
    void setupResults(QVBoxLayout *root);
    void refresh();
    void showDetails();
    void updateRefundAction();
    void showRefund();
    void showChange();
    void showHistory();
    bool m_changing=false;
    QPushButton *m_change,*m_history;
    QLabel *m_changeReason;
    void addTimeline(QVBoxLayout *layout, const Order &order) const;
    QWidget *legCard(const Order &order, int index) const;

    ApplicationController &m_controller;
    BookingService m_service;
    QPushButton *m_refund;
    QLabel *m_reason;
    QTimer *m_expiry;
    QVector<Order> m_results;
    QLineEdit *m_keyword;
    QComboBox *m_filter;
    QComboBox *m_sort;
    QTableWidget *m_list;
    QScrollArea *m_details;
    QLabel *m_summary;
};
} // namespace rail::ui
