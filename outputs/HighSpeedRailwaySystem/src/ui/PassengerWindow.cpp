// 旅客导航和本人订单查询。后台入口不缓存登录状态。
#include "ui/PassengerWindow.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include "ui/pages/TicketPage.h"
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QPropertyAnimation>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

namespace rail::ui {
PassengerWindow::PassengerWindow(ApplicationController &app, const QString &accountFile,
                                 const QString &schedulePath, const QString &localPath)
    : m_app(app), m_accountFile(accountFile), m_schedulePath(schedulePath), m_localPath(localPath),
      m_pages(new QStackedWidget)
{
    setWindowTitle("Aurora Rail");
    setWindowIcon(theme::icon("brand",tokens::cyan,128));
    setMinimumSize(960,580);
    resize(1200,760);
    auto *root = new QWidget;
    root->setObjectName("workspace");
    setCentralWidget(root);
    auto *row = new QHBoxLayout(root);
    row->setContentsMargins(0,0,0,0);
    row->setSpacing(0);
    auto *rail = new QFrame;
    rail->setObjectName("sidebar");
    rail->setFixedWidth(198);
    auto *nav = new QVBoxLayout(rail);
    nav->setContentsMargins(16,28,16,24);
    nav->setSpacing(10);
    auto *brand = new QHBoxLayout;
    brand->addWidget(theme::badge("brand",tokens::cyan,36));
    brand->addWidget(theme::label("Aurora Rail","brand"),1);
    nav->addLayout(brand);
    nav->addSpacing(36);
    auto entry = [nav](const char *icon, const QString &text, const QString &id) {
        auto *button = new QPushButton(theme::icon(icon), "   " + text);
        button->setAccessibleName(text);
        button->setObjectName(id);
        button->setProperty("role","navigation");
        button->setMinimumHeight(48);
        button->setCursor(Qt::PointingHandCursor);
        nav->addWidget(button);
        return button;
    };
    m_home = entry("home","首页","homeEntry");
    m_search = entry("search","车票查询","tickets");
    m_orders = entry("orders","我的订单","myOrders");
    m_marker = new QFrame(rail);
    m_marker->setObjectName("navIndicator");
    m_marker->setFixedSize(4,24);
    m_marker->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_glide = new QPropertyAnimation(m_marker,"pos",this);
    m_glide->setObjectName("navGlide");
    m_glide->setDuration(tokens::transitionMs);
    m_glide->setEasingCurve(QEasingCurve::OutCubic);
    nav->addStretch();
    auto *admin = entry("lock","经营动态","operations");
    admin->setToolTip("需要管理员账号和密码");
    row->addWidget(rail);
    row->addWidget(m_pages,1);
    m_tickets = new TicketPage(app);
    m_pages->addWidget(m_tickets);
    m_pages->addWidget(orderLookup());
    for (auto *entry : {m_home,m_search,m_orders})
        connect(entry,&QPushButton::clicked,this,[this,entry]{ selectPage(entry); });
    connect(admin,&QPushButton::clicked,this,&PassengerWindow::openOperations);
    connect(m_tickets,&TicketPage::viewChanged,this,[this]{ updateNavigation(true); });
    connect(&app,&ApplicationController::preferencesChanged,this,[this]{ updateNavigation(false); });
    updateNavigation(false);
}

void PassengerWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    // 布局完成后再定位指示条，避免首次打开从窗口顶端滑入。
    updateNavigation(false);
}

void PassengerWindow::selectPage(QPushButton *entry)
{
    if (entry==m_orders) {
        if (m_pages->currentWidget()==m_tickets) {
            m_pages->setCurrentIndex(1);
            theme::reveal(m_pages->currentWidget(),m_app.settings().animationEnabled);
        }
        m_phone->setFocus();
    } else {
        m_phone->clear();
        m_proof->clear();
        const bool wasHidden = m_pages->currentWidget()!=m_tickets;
        m_pages->setCurrentWidget(m_tickets);
        if (entry==m_home) m_tickets->showHome();
        else m_tickets->showTickets();
        if (wasHidden) m_tickets->revealCurrent();
    }
    updateNavigation(true);
}

void PassengerWindow::updateNavigation(bool animate)
{
    auto *active = m_pages->currentWidget()!=m_tickets ? m_orders : m_tickets->atHome() ? m_home : m_search;
    for (auto *button : {m_home,m_search,m_orders}) {
        if (button->property("active").toBool()==(button==active)) continue;
        button->setProperty("active",button==active);
        button->style()->unpolish(button);
        button->style()->polish(button);
        button->update();
    }
    const QPoint target(active->x()+1,active->y()+(active->height()-m_marker->height())/2);
    const bool glide = animate && isVisible() && m_app.settings().animationEnabled;
    if (glide && m_glide->state()==QAbstractAnimation::Running && m_glide->endValue().toPoint()==target) return;
    // 快速连点从指示条当前位置继续，选中态和业务页面不等待动画完成。
    m_glide->stop();
    if (!glide || m_marker->pos()==target) {
        m_marker->move(target);
        return;
    }
    m_glide->setStartValue(m_marker->pos());
    m_glide->setEndValue(target);
    m_glide->start();
}

QWidget *PassengerWindow::orderLookup()
{
    auto *page = new QWidget;
    auto *root = new QVBoxLayout(page);
    root->setContentsMargins(36,32,36,32);
    auto *card = new QFrame;
    card->setObjectName("passengerCard");
    card->setFixedWidth(510);
    auto *form = new QVBoxLayout(card);
    form->setContentsMargins(36,32,36,32);
    form->setSpacing(12);
    form->addWidget(theme::label("我的订单","heading"));
    form->addWidget(theme::label("使用购票或候补时填写的信息查询。","secondary"));
    form->addSpacing(12);
    auto field = [form](const QString &id, const QString &title, const QString &hint) {
        auto *edit = new QLineEdit;
        edit->setObjectName(id);
        edit->setProperty("role","ticketInput");
        edit->setPlaceholderText(hint);
        edit->setAccessibleName(title);
        edit->setClearButtonEnabled(true);
        form->addWidget(theme::label(title,"caption"));
        form->addWidget(edit);
        return edit;
    };
    m_phone = field("lookupPhone","联系手机号","11 位手机号");
    m_phone->setMaxLength(11);
    m_proof = field("lookupProof","乘客姓名或单号","任一乘客的完整姓名、订单号或候补号");
    auto *hint = theme::label({},"pending");
    hint->hide();
    form->addWidget(hint);
    auto *buttons = new QHBoxLayout;
    auto *orders = new QPushButton("查询订单");
    orders->setObjectName("lookupOrders");
    orders->setProperty("role","primary");
    auto *wait = new QPushButton("查询候补");
    wait->setObjectName("lookupWait");
    wait->setProperty("role","outline");
    buttons->addWidget(orders,1);
    buttons->addWidget(wait,1);
    form->addSpacing(12);
    form->addLayout(buttons);
    root->addWidget(card,0,Qt::AlignCenter);
    for (auto *edit : {m_phone,m_proof}) connect(edit,&QLineEdit::textChanged,hint,&QLabel::hide);
    connect(m_phone,&QLineEdit::returnPressed,this,[this]{ m_proof->setFocus(); });
    connect(m_proof,&QLineEdit::returnPressed,orders,&QPushButton::click);
    // 从第一次刷新起即限定范围。查询窗口关闭就清除输入，下一位旅客不能直接打开上次结果。
    auto lookup = [this,hint](bool waiting) {
        const PassengerLookup key{m_phone->text().trimmed(),m_proof->text().trimmed()};
        if (!key.valid() || !m_app.bookings().availability().ok()) {
            hint->setText(!key.valid() ? "请填写 11 位手机号和乘客姓名或单号" : "暂时无法查询，请联系管理员");
            hint->show();
            return;
        }
        if (waiting) WaitlistDialog(m_app,this,{},key).exec();
        else OrdersDialog(m_app,this,key).exec();
        m_phone->clear();
        m_proof->clear();
    };
    connect(orders,&QPushButton::clicked,this,[lookup]{ lookup(false); });
    connect(wait,&QPushButton::clicked,this,[lookup]{ lookup(true); });
    return page;
}
}
