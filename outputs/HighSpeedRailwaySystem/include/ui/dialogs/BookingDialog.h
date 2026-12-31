// 直达与联程购票五步对话框。只保存表单、报价与已提交回执，所有业务由控制器提供的服务执行。
#pragma once

#include "services/BookingService.h"
#include "services/TrainSearchTypes.h"
#include "models/SeatInventoryView.h"
#include <QDialog>

class QLabel;
class QScrollArea;
class QLineEdit;
class QCheckBox;
class QComboBox;
class QPushButton;
class QStackedWidget;
class QTableWidget;
namespace rail { class ApplicationController; }

namespace rail::ui {
class JourneySeatPicker;
class BookingDialog final : public QDialog {
    Q_OBJECT
public:
    BookingDialog(ApplicationController &controller, const TrainSearchResult &trip, int count,
                  const SeatInventoryView &inventory, QWidget *parent = nullptr);

    BookingDialog(ApplicationController &controller, const TransferRoute &trip, QWidget *parent = nullptr);

private:
    void setup(ApplicationController &app, const TrainSearchResult *trip, const SeatInventoryView *inventory);
    void journeyPages(ApplicationController &app);
    void showJourneyStep(int step);
    bool prepareJourney();
    void ticketPage(bool issued);
    JourneySeatPicker *m_picker = nullptr;
    QScrollArea *m_journeySummary = nullptr;
    QWidget *route(const TrainSearchResult &trip, const SeatInventoryView &inventory);
    QWidget *preferences(const SeatInventoryView &inventory);
    QWidget *passengers(int count);
    QWidget *summary();
    void showStep(int step);
    void next();
    void displaySeats(const OrderLeg &leg);
    bool preview();
    bool submit();

    BookingService m_service;
    BookingRequest m_request;
    BookingPreview m_offer;
    Order m_ticket;
    bool m_demo;
    int m_step = 0;
    QVector<QLabel *> m_steps;
    QLabel *m_title;
    QLabel *m_error;
    QLabel *m_amount;
    QLabel *m_note;
    QLabel *m_receipt;
    QLabel *m_remaining;
    QStackedWidget *m_pages;
    QComboBox *m_position;
    QComboBox *m_carriage;
    QCheckBox *m_fallback;
    QLineEdit *m_phone;
    QVector<QLineEdit *> m_names;
    QTableWidget *m_seats;
    QPushButton *m_back;
    QPushButton *m_next;
};
} // namespace rail::ui
