// 逐段选座和整单确认。只有本人确认后的提交动作调用写服务。
#pragma once
#include "services/ChangeTypes.h"
#include <QDialog>
class QStackedWidget;
class QLabel;
class QCheckBox;
class QLineEdit;
class QPushButton;
class QScrollArea;
namespace rail { class ApplicationController; }
namespace rail::ui {
class JourneySeatPicker;
class ChangeDialog final : public QDialog {
    Q_OBJECT
public:
    ChangeDialog(ApplicationController &app,const Order &order,const TransferRoute &route,QWidget *parent=nullptr);
private:
    void preview();
    void submit();
    void editSeats();
    ApplicationController &m_app;
    ChangeRequest m_request;
    ChangePreview m_preview;
    JourneySeatPicker *m_picker;
    QStackedWidget *m_pages;
    QScrollArea *m_review;
    QLineEdit *m_phone;
    QLabel *m_message;
    QCheckBox *m_consent;
    QPushButton *m_next,*m_back;
};
}
