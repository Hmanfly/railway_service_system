// 核验、只读影响预览和正式凭证。对话框只发送身份、请求键和确认版本。
#pragma once
#include "services/RefundService.h"
#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QStackedWidget;
namespace rail { class ApplicationController; }

namespace rail::ui {
class InventoryMatrix;
class IntervalStrip;
class RefundDialog final : public QDialog {
    Q_OBJECT
public:
    RefundDialog(ApplicationController &controller, const QString &orderID, QWidget *parent = nullptr, bool passenger = false);

private:
    QWidget *identityPage();
    QWidget *impactPage();
    void showStep(int step);
    void advance();
    void showCard();
    void displayLeg();
    void animateReceipt(int before, int after);

    bool m_passenger;
    ApplicationController &m_controller;
    RefundRequest m_request;
    RefundPreview m_preview;
    RefundResult m_result;
    QVector<QLabel *> m_steps;
    QLineEdit *m_phone;
    QStackedWidget *m_pages;
    QScrollArea *m_card;
    QComboBox *m_leg;
    QComboBox *m_view;
    QLabel *m_count;
    QLabel *m_caption;
    IntervalStrip *m_strip;
    InventoryMatrix *m_matrix;
    QCheckBox *m_confirm;
    QLabel *m_error;
    QPushButton *m_back;
    QPushButton *m_next;
    int m_step = 0;
    bool m_animate = false;
};
} // namespace rail::ui
