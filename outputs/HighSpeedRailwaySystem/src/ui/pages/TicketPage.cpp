// 直达和中转共享输入。只在查询时创建当前结果页，条件变化立即撤下旧报价。
#include "ui/pages/TicketPage.h"
#include "infrastructure/ApplicationController.h"
#include "services/OrderRules.h"
#include "ui/Theme.h"
#include "ui/dialogs/TrainSearchDialog.h"
#include "ui/dialogs/TransferSearchDialog.h"
#include "ui/widgets/Banner.h"
#include <QButtonGroup>
#include <QComboBox>
#include <QDateEdit>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QVariantAnimation>
#include <QPushButton>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
// 只旋转图标，按钮点击区域始终不变。半圈后两支箭头恰好互换。
QIcon swapIcon(qreal angle)
{
    QPixmap image(52,52);
    image.setDevicePixelRatio(2);
    image.fill(Qt::transparent);
    QPainter pen(&image);
    pen.setRenderHint(QPainter::Antialiasing);
    pen.translate(13,13);
    pen.rotate(angle);
    pen.setPen(QPen(QColor(tokens::cyan),1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
    for (int i=0;i<2;++i) {
        pen.drawLine(-9,-3,9,-3);
        pen.drawLine(9,-3,5,-7);
        pen.rotate(180);
    }
    pen.end();
    return QIcon(image);
}
}

QPushButton *TicketPage::swapButton()
{
    auto *swap = new QPushButton;
    swap->setObjectName("swapStations");
    swap->setToolTip("交换出发站与到达站");
    swap->setAccessibleName(swap->toolTip());
    swap->setCursor(Qt::PointingHandCursor);
    swap->setFixedSize(36,38);
    swap->setIconSize({26,26});
    swap->setIcon(swapIcon(0));
    auto *spin = new QVariantAnimation(swap);
    spin->setObjectName("swapMotion");
    spin->setDuration(tokens::transitionMs);
    spin->setEasingCurve(QEasingCurve::InOutCubic);
    connect(spin,&QVariantAnimation::valueChanged,swap,[swap](const QVariant &angle){
        swap->setIcon(swapIcon(angle.toReal()));
    });
    connect(swap,&QPushButton::clicked,this,[this,spin]{
        const auto start = m_from->currentText();
        m_from->setCurrentText(m_to->currentText());
        m_to->setCurrentText(start);
        if (!m_app.settings().animationEnabled) return;
        const auto angle = spin->state()==QAbstractAnimation::Running ? spin->currentValue().toReal() : 0;
        spin->stop();
        spin->setStartValue(angle);
        spin->setEndValue(180.0);
        spin->start();
    });
    connect(&m_app,&ApplicationController::preferencesChanged,swap,[this,swap,spin]{
        if (m_app.settings().animationEnabled) return;
        spin->stop();
        swap->setIcon(swapIcon(0));
    });
    return swap;
}

TicketPage::TicketPage(ApplicationController &app)
    : m_app(app), m_layout(new QVBoxLayout(this)), m_from(new QComboBox), m_to(new QComboBox),
      m_class(new QComboBox), m_day(new QDateEdit), m_count(new QSpinBox),
      m_transfer(new QPushButton("中转")), m_submit(new QPushButton("查询车票")),
      m_banner(new Banner(this,true)), m_hint(theme::label({},"secondary"))
{
    setObjectName("ticketPage");
    m_layout->setContentsMargins(32,28,32,24);
    m_layout->setSpacing(22);
    m_layout->addStretch(1);
    m_banner->setMaximumHeight(318);
    m_layout->addWidget(m_banner,4);
    auto *card = new QFrame;
    card->setObjectName("passengerCard");
    auto *grid = new QGridLayout(card);
    grid->setContentsMargins(24,18,24,24);
    grid->setVerticalSpacing(10);
    grid->setHorizontalSpacing(12);
    auto *modes = new QButtonGroup(this);
    auto *direct = new QPushButton("直达");
    direct->setObjectName("directMode");
    m_transfer->setObjectName("transferMode");
    auto *tabs = new QHBoxLayout;
    tabs->setSpacing(4);
    for (auto *mode : {direct,m_transfer}) {
        mode->setCheckable(true);
        mode->setProperty("role","tripTab");
        modes->addButton(mode);
        tabs->addWidget(mode);
    }
    direct->setChecked(true);
    tabs->addStretch();
    if (app.isPractice()) tabs->addWidget(theme::label("模拟线路 · 本地保存","caption"));
    grid->addLayout(tabs,0,0,1,7);
    grid->setRowMinimumHeight(0,46);
    auto field = [grid](int i,QWidget *widget,const QString &id,const QString &name,int stretch) {
        widget->setObjectName(id);
        widget->setAccessibleName(name);
        widget->setMinimumHeight(44);
        grid->addWidget(theme::label(name,"caption"),1,i);
        grid->addWidget(widget,2,i);
        grid->setColumnStretch(i,stretch);
    };
    for (auto *station : {m_from,m_to}) {
        station->setEditable(true);
        station->setInsertPolicy(QComboBox::NoInsert);
        station->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        station->setMinimumWidth(94);
        connect(station,&QComboBox::currentTextChanged,this,&TicketPage::resetResults);
    }
    field(0,m_from,"origin","出发站",4);
    grid->addWidget(swapButton(),2,1);
    field(2,m_to,"destination","到达站",4);
    m_day->setMinimumWidth(142);
    m_day->setCalendarPopup(true);
    m_day->setDisplayFormat("yyyy-MM-dd");
    field(3,m_day,"travelDate","乘车日期",3);
    m_count->setRange(1,orders::maxPassengers);
    m_count->setMinimumWidth(66);
    field(4,m_count,"travellers","人数",1);
    m_class->addItem("二等座",int(SeatClass::Second));
    m_class->addItem("一等座",int(SeatClass::First));
    m_class->addItem("商务座",int(SeatClass::Business));
    field(5,m_class,"travelClass","席别",2);
    m_submit->setObjectName("searchTickets");
    m_submit->setProperty("role","primary");
    m_submit->setMinimumHeight(44);
    grid->addWidget(m_submit,2,6);
    m_layout->addWidget(card);
    m_hint->setObjectName("ticketHint");
    m_hint->setWordWrap(true);
    m_layout->addWidget(m_hint);
    m_layout->addStretch(2);
    connect(m_day,&QDateEdit::dateChanged,this,&TicketPage::resetResults);
    connect(m_count,&QSpinBox::valueChanged,this,&TicketPage::resetResults);
    connect(m_class,&QComboBox::currentIndexChanged,this,&TicketPage::resetResults);
    connect(m_transfer,&QPushButton::toggled,this,[this] {
        if (m_results) search();
        else resetResults();
    });
    connect(m_submit,&QPushButton::clicked,this,&TicketPage::search);
    connect(m_from->lineEdit(),&QLineEdit::returnPressed,m_to,[this]{ m_to->setFocus(); });
    connect(m_to->lineEdit(),&QLineEdit::returnPressed,m_submit,&QPushButton::click);
    m_banner->setMotionEnabled(app.settings().animationEnabled);
    connect(&app,&ApplicationController::preferencesChanged,this,[this]{
        m_banner->setMotionEnabled(m_app.settings().animationEnabled);
    });
    connect(&app,&ApplicationController::plansChanged,this,&TicketPage::reloadStations);
    reloadStations();
}

void TicketPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    const bool narrow = width() < 880;
    const int gap = narrow ? 14 : 28;
    m_layout->setContentsMargins(gap,gap,gap,gap);
    m_layout->setSpacing(narrow ? 12 : 20);
    auto *form = static_cast<QGridLayout *>(findChild<QFrame *>("passengerCard")->layout());
    form->setContentsMargins(gap,14,gap,20);
    form->setHorizontalSpacing(narrow ? 8 : 12);
}

bool TicketPage::atHome() const
{
    return !m_banner->isHidden();
}

void TicketPage::revealCurrent()
{
    if (atHome()) theme::reveal(m_banner,m_app.settings().animationEnabled);
    else theme::reveal(m_results,m_app.settings().animationEnabled);
}

// 首页与结果页共用同一个表单。返回首页只撤下旧报价，不重置旅客的输入。
void TicketPage::showHome()
{
    const bool returning = !atHome();
    m_banner->show();
    resetResults();
    if (returning) revealCurrent();
    emit viewChanged();
}

void TicketPage::showTickets()
{
    if (m_results || !m_submit->isEnabled()) return;
    search();
}

void TicketPage::reloadStations()
{
    showHome();
    const auto names = m_app.stationNames();
    const auto query = m_app.suggestedQuery();
    for (auto *station : {m_from,m_to}) {
        station->clear();
        station->addItems(names);
    }
    m_from->setCurrentText(query.startStation);
    m_to->setCurrentText(query.endStation);
    m_class->setCurrentIndex(m_class->findData(int(query.seatClass)));
    m_day->setDate(query.serviceDate.isValid() ? query.serviceDate : m_app.now().date());
    m_hint->hide();
    m_submit->setEnabled(!names.isEmpty() && m_app.trainStatus().ok());
    if (!m_submit->isEnabled()) {
        m_hint->setText("暂无可查询的车次，请联系管理员添加或恢复班次。");
        m_hint->show();
    }
}

void TicketPage::resetResults()
{
    if (m_results) {
        m_layout->removeWidget(m_results);
        m_results->hide();
        m_results->deleteLater();
        m_results = nullptr;
    }
    if (m_banner->isHidden() && m_submit->isEnabled()) {
        m_layout->setStretch(m_layout->count()-1,2);
        m_hint->setText("条件已更改，请重新查询车票。");
        m_hint->show();
        return;
    }
    m_banner->show();
    m_layout->setStretch(0,1);
    m_layout->setStretch(m_layout->count()-1,2);
    m_hint->setVisible(!m_submit->isEnabled());
}

void TicketPage::search()
{
    resetResults();
    const TrainSearchQuery query{m_from->currentText().trimmed(),m_to->currentText().trimmed(),
        m_day->date(),SeatClass(m_class->currentData().toInt()),m_count->value()};
    if (query.startStation.isEmpty() || query.endStation.isEmpty() || query.startStation==query.endStation) {
        m_hint->setText("请选择不同的出发站和到达站。");
        m_hint->show();
        return;
    }
    QDialog *page;
    if (m_transfer->isChecked()) {
        auto *transfer = new TransferSearchDialog(m_app,this,query);
        transfer->showPassengerResults();
        page = transfer;
    } else {
        auto *direct = new TrainSearchDialog(m_app,this);
        direct->showPassengerResults(query);
        page = direct;
    }
    m_hint->hide();
    m_banner->hide();
    m_layout->setStretch(0,0);
    m_layout->setStretch(m_layout->count()-1,0);
    page->setWindowFlags(Qt::Widget);
    page->layout()->setContentsMargins(0,0,0,0);
    page->setMinimumSize(0,0);
    // 只有车次表格和路线列表滚动。独立窗口的尺寸提示不能把底部购票栏推到视口外。
    page->layout()->setSizeConstraint(QLayout::SetNoConstraint);
    page->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    m_results = page;
    m_layout->insertWidget(m_layout->count()-1,page,10);
    connect(page,&QDialog::finished,this,[this,page]{ if (m_results==page) showHome(); });
    revealCurrent();
    emit viewChanged();
}
}
