// 原票在提交前始终有效。自动建议、手选、最终确认均交给服务复核。
#include "TicketText.h"
#include "ui/dialogs/ChangeDialog.h"
#include "ui/dialogs/ChangeHistoryDialog.h"
#include "ui/widgets/JourneySeatPicker.h"
#include "services/JourneyRequest.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QUuid>

namespace rail::ui {
ChangeDialog::ChangeDialog(ApplicationController &app,const Order &order,const TransferRoute &route,QWidget *parent)
    : QDialog(parent),m_app(app),m_pages(new QStackedWidget),m_review(new QScrollArea),m_phone(new QLineEdit),
      m_message(theme::label({},"ticketError")),m_consent(new QCheckBox("确认全部乘客、行程与模拟结算")),
      m_next(new QPushButton),m_back(new QPushButton("重新选座"))
{
    setObjectName("changeDialog");
    setWindowTitle("整单改签 · 本地模拟结算");
    resize(1110,710);
    setMinimumSize(960,580);
    m_request={order.orderID,journey::fromRoute(route,QUuid::createUuid().toString(QUuid::Id128))};
    m_request.replacement.passengerNames=order.passengerNames;
    const auto &legs=route.itinerary.legs;
    if (!legs.isEmpty() && !order.legs.isEmpty()) {
        m_request.allowEndpointChange=app.bookings().describe(order.legs.first()).from.stationName!=legs.first().fromStation
            || app.bookings().describe(order.legs.last()).to.stationName!=legs.last().toStation;
        if (m_request.allowEndpointChange) m_consent->setText("确认更换起终站、全体乘客行程与模拟结算");
    }
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(24,20,24,20);
    auto *top=new QHBoxLayout;
    top->addWidget(theme::badge("transfer",tokens::cyan,38));
    top->addWidget(theme::label("整单改签","heading"));
    auto *names=theme::label(order.passengerNames.join("   /   "),"secondary");
    names->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    names->setToolTip(names->text());
    top->addWidget(names,1);
    m_phone->setObjectName("changePhone");
    m_phone->setProperty("role","ticketInput");
    m_phone->setPlaceholderText("输入原订单联系手机号");
    m_phone->setMinimumWidth(214);
    m_phone->setMaxLength(11);
    top->addWidget(m_phone);
    if (app.isDemo()) {
        auto *fill=new QPushButton("填入模拟号码");
        fill->setObjectName("demoChangePhone");
        top->addWidget(fill);
        connect(fill,&QPushButton::clicked,this,[this,phone=order.phoneNumber]{m_phone->setText(phone);});
    }
    layout->addLayout(top);
    m_picker=new JourneySeatPicker(app,m_request.replacement,order.orderID);
    m_pages->addWidget(m_picker);
    m_review->setWidgetResizable(true);
    m_review->setFrameShape(QFrame::NoFrame);
    m_pages->addWidget(m_review);
    layout->addWidget(m_pages,1);
    m_message->setWordWrap(true);
    m_message->setObjectName("changeMessage");
    layout->addWidget(m_message);
    auto *bottom=new QHBoxLayout;
    bottom->addWidget(theme::label("整单替换，确认前原票有效。仅模拟差额结算。","caption"),1);
    m_consent->setObjectName("changeConsent");
    bottom->addWidget(m_consent);
    bottom->addWidget(m_back);
    m_next->setObjectName("changeNext");
    m_next->setProperty("role","primary");
    bottom->addWidget(m_next);
    layout->addLayout(bottom);
    connect(m_back,&QPushButton::clicked,this,&ChangeDialog::editSeats);
    connect(m_consent,&QCheckBox::toggled,m_next,&QPushButton::setEnabled);
    connect(m_next,&QPushButton::clicked,this,[this] {
        if (m_pages->currentIndex()==0) preview();
        else if (m_consent->isHidden()) accept();
        else if (m_consent->isChecked()) submit();
    });
    editSeats();
}

void ChangeDialog::editSeats()
{
    m_consent->hide();
    m_consent->setChecked(false);
    m_phone->show();
    if (auto *button=findChild<QPushButton *>("demoChangePhone")) button->show();
    m_back->hide();
    m_message->clear();
    m_next->setText("核对改签方案");
    m_next->setEnabled(true);
    m_pages->setCurrentIndex(0);
    m_picker->refresh();
}

void ChangeDialog::preview()
{
    auto &r=m_request.replacement;
    r.phoneNumber=m_phone->text();
    if (auto status=m_picker->apply(r); !status.ok()) { m_message->setText(status.message); return; }
    auto status=m_app.changes().previewChange(m_request,m_preview);
    if (!status.ok()) { m_message->setText(status.message); return; }
    m_message->clear();
    m_phone->hide();
    if (auto *button=findChild<QPushButton *>("demoChangePhone")) button->hide();
    m_review->setWidget(changeComparison(m_preview.proposal,r.passengerNames,m_preview.availableSeats));
    m_pages->setCurrentIndex(1);
    theme::reveal(m_review->widget(),m_app.settings().animationEnabled);
    m_consent->show();
    m_back->show();
    m_next->setText("确认改签");
    m_next->setEnabled(false);
}

void ChangeDialog::submit()
{
    m_next->setEnabled(false);
    m_back->setEnabled(false);
    ChangeRecord receipt;
    auto status=m_app.changes().changeOrder(m_request,m_preview,receipt);
    if (!status.ok()) {
        m_back->setEnabled(true);
        editSeats();
        m_message->setText(status.message+"。请重新核对后再提交。");
        return;
    }
    m_review->setWidget(changeComparison(receipt,m_request.replacement.passengerNames));
    m_review->setObjectName("changeReceipt");
    theme::reveal(m_review->widget(),m_app.settings().animationEnabled);
    m_back->hide();
    m_consent->hide();
    m_message->setText(status.message);
    m_next->setText("返回订单");
    m_next->setEnabled(true);
    setWindowTitle("改签成功 · 课程设计模拟凭证");
}
}
