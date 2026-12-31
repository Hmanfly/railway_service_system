// 条件变更时撤下旧快照，选择方案只更新右侧时间轴。所有排序和库存筛选均由服务执行。
#include "ui/dialogs/TransferSearchDialog.h"
#include "infrastructure/ApplicationController.h"
#include "ui/widgets/RouteTimeline.h"
#include "ui/Theme.h"
#include "services/OrderRules.h"
#include "TicketText.h"
#include "services/TransferSearchService.h"
#include <QCheckBox>
#include <QtConcurrentRun>
#include <QFutureWatcher>
#include <QButtonGroup>
#include <QComboBox>
#include <QDateEdit>
#include <QGridLayout>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <limits>

namespace rail::ui {
namespace {
QScrollArea *makeScrollArea(const QString &name)
{
    auto *area = new QScrollArea;
    area->setObjectName(name);
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setMinimumWidth(0);
    return area;
}

QPushButton *card(const TransferRoute &route, int index)
{
    auto *choice = new QPushButton;
    choice->setProperty("role", "route");
    choice->setObjectName(QString("routeCard%1").arg(index));
    choice->setCursor(Qt::PointingHandCursor);
    choice->setCheckable(true);
    choice->setAutoDefault(false);
    choice->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto *body = new QGridLayout(choice);
    body->setContentsMargins(17, 13, 17, 13);
    body->setHorizontalSpacing(14);
    body->setVerticalSpacing(6);
    body->setColumnStretch(1, 1);
    body->setSizeConstraint(QLayout::SetMinimumSize);
    const auto &trip = route.itinerary;
    const auto first = trip.legs.first().departureTime;
    const auto last = trip.legs.last().arrivalTime;
    QString span = first.toString("HH:mm") + "   →   " + last.toString("HH:mm");
    const auto days = first.date().daysTo(last.date());
    if (days) span += QString("  %1%2 天").arg(days > 0 ? "+" : "").arg(days);
    const auto changes = trip.transferCount ? QString("换乘 %1 次").arg(trip.transferCount) : QString("直达");
    const auto detail = ticket::elapsed(first.msecsTo(last)) + "    ·    " + changes;
    body->addWidget(theme::label(span, "heading"), 0, 0, 1, 2);
    body->addWidget(theme::label(ticket::money(route.groupFare), "time"), 0, 2, Qt::AlignRight);
    body->addWidget(theme::label(detail, "secondary"), 1, 0, 1, 2);
    const bool waiting = route.status == RouteStatus::WAITLIST_REQUIRED;
    body->addWidget(theme::label(waiting ? "需候补" : "可购票", waiting ? "pending" : "status"), 1, 2, Qt::AlignRight);
    body->setRowMinimumHeight(2, 2);
    QStringList text{span, detail, ticket::money(route.groupFare),waiting?"需候补":"可购票"};
    const int end = int(trip.legs.size()) + 3;
    body->addWidget(theme::label("每人 " + ticket::money(trip.totalFare)
                         + QString("    ·    %1 人合计").arg(route.passengerCount),"caption"),end,0,1,3);
    for (int i = 0; i < trip.legs.size(); ++i) {
        const auto &leg = trip.legs.at(i);
        const auto stops = leg.fromStation + "  →  " + leg.toStation;
        const auto seats = QString("余 %1 张").arg(trip.availableSeatsByLeg.at(i));
        body->addWidget(theme::label(route.trainNumbers.at(i), "current"), i + 3, 0);
        body->addWidget(theme::label(stops, "body"), i + 3, 1);
        const bool shortfall = route.legStatus.value(i) == RouteStatus::WAITLIST_REQUIRED;
        body->addWidget(theme::label(shortfall ? seats+" · 缺票" : seats, shortfall ? "pending" : "status"), i+3,2,Qt::AlignRight);
        text << route.trainNumbers.at(i) << stops << seats;
    }
    choice->setAccessibleName(text.join("，"));
    for (auto *child : choice->findChildren<QLabel *>()) child->setAttribute(Qt::WA_TransparentForMouseEvents);
    return choice;
}
} // namespace

TransferSearchDialog::TransferSearchDialog(const ApplicationController &controller, QWidget *parent,
                                           std::optional<TrainSearchQuery> initial)
    : QDialog(parent), m_controller(controller), m_from(new QComboBox), m_to(new QComboBox),
      m_date(new QDateEdit), m_time(new QTimeEdit), m_class(new QComboBox), m_count(new QSpinBox),
      m_transfers(new QSpinBox), m_wait(new QSpinBox), m_sort(new QComboBox),
      m_summary(theme::label({}, "metric")), m_empty(theme::label({}, "secondary")),
      m_results(new QWidget), m_cards(makeScrollArea("routeChoices")), m_timeline(makeScrollArea("timelineScroll")),
      m_title(theme::label({}, "time")), m_fare(theme::label({}, "current"))
{
    setObjectName("transferSearchDialog");
    setWindowTitle(controller.isDemo() ? "中转换乘 · 课程设计测试数据" : "中转换乘");
    resize(1150, 720);
    setMinimumSize(960, 580);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(12);
    auto *heading = new QHBoxLayout;
    heading->addWidget(theme::badge("transfer", tokens::cyan, 38));
    heading->addWidget(theme::label("中转换乘", "heading"));
    heading->addSpacing(6);
    heading->addWidget(theme::label("联程方案比较", "secondary"));
    heading->addStretch();
    if (controller.isDemo()) {
        const auto names = controller.demoJourney();
        for (int i = 1; i < names.size(); ++i) {
            auto *example = new QPushButton(i == 1 ? "三段示例" : "四段示例");
            example->setObjectName(QString("sampleRoute%1").arg(i+2));
            heading->addWidget(example);
            connect(example,&QPushButton::clicked,this,[this,names,i] {
                m_from->setCurrentText(names.first());
                m_to->setCurrentText(names.at(i));
                m_date->setDate(m_controller.suggestedQuery().serviceDate);
                m_time->setTime(QTime(0,0));
                m_count->setValue(2);
                m_class->setCurrentIndex(0);
                m_transfers->setValue(i+1);
                m_wait->setValue(m_controller.settings().minTransferMinutes);
                m_inclusive->setChecked(true);
                search();
            });
        }
    }
    heading->addWidget(theme::label(controller.isDemo() ? "课程设计测试数据  ·  虚构线路" : "本地库存", "chip"));
    auto *toolbar = new QWidget;
    toolbar->setObjectName("transferToolbar");
    heading->setContentsMargins(0,0,0,0);
    toolbar->setLayout(heading);
    layout->addWidget(toolbar);
    inputs(layout, initial ? *initial : controller.suggestedQuery());
    resultPanel(layout);
    actions(layout);
    connect(&controller, &ApplicationController::recordsChanged,this,[this]{if (m_displayRevision!=m_controller.revision()) search();});
    connect(&controller, &ApplicationController::plansChanged,this,[this]{
        for (auto *field:{m_from,m_to}) {
            auto text=field->currentText();
            QSignalBlocker guard(field);
            field->clear();field->addItems(m_controller.stationNames());field->setCurrentText(text);
        }
        search();
    });
    connect(&controller, &ApplicationController::waitlistChanged, this, &TransferSearchDialog::search);
    search();
    m_from->setFocus();
}

// 改签模式锁定乘客，端点默认沿用原订单。异步任务只读取移除本单占用后的独立快照。
void TransferSearchDialog::selectForChange(ApplicationController &app,const QString &orderID)
{
    m_changeApp=&app;
    m_writer=nullptr;
    m_changeID=orderID;
    setWindowTitle("整单改签 · 选择新行程");
    m_from->setEnabled(false);
    m_to->setEnabled(false);
    m_count->setEnabled(false);
    auto *unlock=new QCheckBox("更换起终站");
    unlock->setObjectName("changeEndpoints");
    static_cast<QVBoxLayout *>(layout())->insertWidget(1,unlock);
    connect(unlock,&QCheckBox::toggled,this,[this,from=m_from->currentText(),to=m_to->currentText()](bool enabled){
        m_from->setEnabled(enabled);
        m_to->setEnabled(enabled);
        if (!enabled) {m_from->setCurrentText(from);m_to->setCurrentText(to);}
        clearResults("请核对起终站并重新搜索");
    });
    m_inclusive->hide();
    m_inclusive->setChecked(false);
    for (auto *button:findChildren<QPushButton *>())
        if (button->objectName().startsWith("sampleRoute") || button->property("writer").toBool()) button->hide();
    m_book->setText("改签至此行程");
    m_book->show();
    connect(m_book,&QPushButton::clicked,this,[this] {
        if (m_selected<0 || m_selected>=m_data.routes.size()) return;
        m_choice=m_data.routes.at(m_selected);
        accept();
    });
    search();
}

void TransferSearchDialog::inputs(QVBoxLayout *layout, const TrainSearchQuery &initial)
{
    const auto names = m_controller.stationNames();
    for (auto *station : {m_from, m_to}) {
        station->setEditable(true);
        station->setInsertPolicy(QComboBox::NoInsert);
        station->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        station->addItems(names);
    }
    m_from->setCurrentText(initial.startStation);
    m_to->setCurrentText(initial.endStation);
    m_date->setDateRange(QDate(1, 1, 1), QDate(9999, 12, 31));
    m_date->setCalendarPopup(true);
    m_date->setDisplayFormat("yyyy-MM-dd");
    m_date->setDate(initial.serviceDate);
    m_time->setDisplayFormat("HH:mm");
    for (auto type : {SeatClass::Second, SeatClass::First, SeatClass::Business})
        m_class->addItem(ticket::type(type), int(type));
    m_class->setCurrentIndex(m_class->findData(int(initial.seatClass)));
    m_count->setRange(1, orders::maxPassengers);
    m_count->setValue(initial.passengerCount);
    for (auto *input : {m_transfers, m_wait}) {
        input->setRange(0, std::numeric_limits<int>::max());
        input->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    }
    m_transfers->setMaximum(m_controller.settings().maxTransfers);
    m_wait->setMinimum(m_controller.settings().minTransferMinutes);
    m_transfers->setValue(m_controller.settings().maxTransfers);
    m_wait->setValue(m_controller.settings().minTransferMinutes);
    auto *fields = new QGridLayout;
    fields->setHorizontalSpacing(10);
    fields->setVerticalSpacing(5);
    const auto field = [fields](int i, QWidget *input, const QString &name, const QString &title) {
        input->setObjectName(name);
        input->setAccessibleName(title);
        fields->addWidget(theme::label(title, "caption"), 0, i);
        fields->addWidget(input, 1, i);
        fields->setColumnStretch(i, i < 3 ? 4 : 3);
    };
    field(0, m_from, "startStation", "出发站");
    field(1, m_to, "endStation", "到达站");
    field(2, m_date, "serviceDate", "上车日期");
    field(3, m_time, "earliestDeparture", "最早出发");
    field(4, m_class, "seatClass", "席别");
    field(5, m_count, "passengerCount", "人数");
    field(6, m_transfers, "maxTransfers", "最多换乘");
    field(7, m_wait, "minTransferMinutes", "最短间隔 (分)");
    auto *submit = new QPushButton("查询路线");
    submit->setObjectName("searchRoutes");
    submit->setProperty("role", "primary");
    submit->setDefault(true);
    fields->addWidget(submit, 1, 8);
    auto *form = new QWidget;
    form->setObjectName("transferForm");
    fields->setContentsMargins(0,0,0,0);
    form->setLayout(fields);
    layout->addWidget(form);
    connect(submit, &QPushButton::clicked, this, &TransferSearchDialog::search);
    const auto reset = [this] { clearResults("条件已更改，请重新查询路线。"); };
    for (auto *input : {m_from, m_to, m_class}) connect(input, &QComboBox::currentTextChanged, this, reset);
    for (auto *input : {m_count, m_transfers, m_wait}) connect(input, &QSpinBox::valueChanged, this, reset);
    connect(m_date, &QDateEdit::dateChanged, this, reset);
    connect(m_time, &QTimeEdit::timeChanged, this, reset);
}

void TransferSearchDialog::resultPanel(QVBoxLayout *layout)
{
    auto *bar = new QHBoxLayout;
    bar->setObjectName("transferOptions");
    m_summary->setObjectName("routeSummary");
    m_summary->setWordWrap(true);
    bar->addWidget(m_summary, 1);
    m_cancel = new QPushButton("取消搜索");
    m_cancel->setObjectName("cancelSearch");
    bar->addWidget(m_cancel);
    connect(m_cancel,&QPushButton::clicked,this,[this] { clearResults("已取消搜索，未保留部分结果。"); });
    m_inclusive = new QCheckBox("含候补路线");
    m_inclusive->setObjectName("includeWaitlist");
    bar->addWidget(m_inclusive);
    connect(m_inclusive,&QCheckBox::toggled,this,&TransferSearchDialog::search);
    bar->addWidget(theme::label("排序", "caption"));
    m_sort->setObjectName("routeSort");
    m_sort->setAccessibleName("路线排序");
    m_sort->addItem("最早到达", int(TransferSortMode::Arrival));
    m_sort->addItem("耗时最短", int(TransferSortMode::Duration));
    m_sort->addItem("票价最低", int(TransferSortMode::Fare));
    m_sort->addItem("换乘最少", int(TransferSortMode::Transfers));
    bar->addWidget(m_sort);
    layout->addLayout(bar);
    m_empty->setObjectName("routeEmpty");
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignCenter);
    layout->addWidget(m_empty, 1);
    auto *columns = new QHBoxLayout(m_results);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(16);
    columns->addWidget(m_cards, 4);
    auto *detail = new QFrame;
    detail->setObjectName("routeDetails");
    auto *panel = new QVBoxLayout(detail);
    panel->setContentsMargins(2, 14, 2, 10);
    auto *header = new QHBoxLayout;
    header->setContentsMargins(18, 0, 18, 6);
    m_title->setObjectName("routeTitle");
    m_fare->setObjectName("routeFare");
    header->addWidget(m_title);
    header->addStretch();
    header->addWidget(m_fare);
    panel->addLayout(header);
    auto *divider = new QFrame;
    divider->setProperty("role", "line");
    divider->setFixedHeight(1);
    panel->addWidget(divider);
    panel->addWidget(m_timeline, 1);
    columns->addWidget(detail, 5);
    layout->addWidget(m_results, 1);
    connect(m_sort, &QComboBox::currentIndexChanged, this, &TransferSearchDialog::search);
}

void TransferSearchDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    if (!m_passenger) return;
    const bool narrow = width()<878;
    findChild<QFrame *>("routeDetails")->setVisible(!narrow);
    m_detailButton->setVisible(narrow);
}

void TransferSearchDialog::showPassengerResults()
{
    m_passenger = true;
    connect(m_detailButton,&QPushButton::clicked,this,[this] {
        if (m_selected<0 || m_selected>=m_data.routes.size()) return;
        QDialog detail(this);
        detail.setWindowTitle("行程详情");
        detail.resize(600,530);
        auto *root = new QVBoxLayout(&detail);
        auto *scroll = makeScrollArea("timelineScroll");
        scroll->setWidget(new RouteTimeline(m_data.routes.at(m_selected),m_controller.settings().animationEnabled));
        root->addWidget(scroll);
        detail.exec();
    });
    findChild<QWidget *>("transferToolbar")->hide();
    findChild<QLabel *>("transferHelp")->hide();
    findChild<QWidget *>("transferForm")->hide();
    for (const auto *name : {"journeyOrders","journeyQueue"})
        findChild<QPushButton *>(name)->hide();
    auto *options = new QPushButton("换乘条件");
    options->setObjectName("transferLimits");
    findChild<QHBoxLayout *>("transferOptions")->addWidget(options);
    connect(options, &QPushButton::clicked, this, [this] {
        QDialog dialog(this);
        dialog.setWindowTitle("换乘条件");
        auto *form = new QFormLayout(&dialog);
        auto *time = new QTimeEdit(m_time->time());
        time->setDisplayFormat("HH:mm");
        auto *changes = new QSpinBox;
        changes->setRange(qMin(1,m_transfers->maximum()),m_transfers->maximum());
        changes->setValue(m_transfers->value());
        auto *wait = new QSpinBox;
        wait->setRange(m_wait->minimum(),1440*3);
        wait->setValue(m_wait->value());
        form->addRow("最早出发",time);
        form->addRow("最多换乘",changes);
        form->addRow("最短间隔（分钟）",wait);
        auto *apply = new QPushButton("应用");
        apply->setProperty("role","primary");
        form->addRow(apply);
        connect(apply,&QPushButton::clicked,&dialog,&QDialog::accept);
        if (dialog.exec()!=QDialog::Accepted) return;
        m_time->setTime(time->time());
        m_transfers->setValue(changes->value());
        m_wait->setValue(wait->value());
        search();
    });
    search();
}

TransferSearchQuery TransferSearchDialog::query() const
{
    return {m_from->currentText(), m_to->currentText(), m_date->date(), m_count->value(),
            SeatClass(m_class->currentData().toInt()), m_transfers->value(), m_wait->value(), m_time->time(),
            m_budget, m_inclusive->isChecked() ? TransferMode::IncludeWaitlist : TransferMode::AvailableOnly, m_passenger};
}

void TransferSearchDialog::clearResults(const QString &message)
{
    stopSearch();
    m_selected = -1;
    m_book->setEnabled(false);
    m_queue->setEnabled(false);
    if (m_passenger) m_queue->hide();
    m_compare->setEnabled(false);
    m_detailButton->setEnabled(false);
    m_data = {};
    m_results->hide();
    delete m_cards->takeWidget();
    delete m_timeline->takeWidget();
    m_summary->clear();
    m_empty->setText(message);
    m_empty->show();
}

TransferSearchDialog::~TransferSearchDialog()
{
    stopSearch();
}

void TransferSearchDialog::stopSearch()
{
    if (m_budget.cancelled) m_budget.cancelled->store(true);
    m_budget.cancelled.reset();
    m_cancel->hide();
}

void TransferSearchDialog::search()
{
    m_displayRevision=m_controller.revision();
    clearResults("正在核对可行时刻与全程库存…");
    TransferSnapshot snapshot;
    if (auto status = m_changeApp ? m_changeApp->changes().snapshot(m_changeID,snapshot)
                                  : m_controller.transferSnapshot(snapshot); !status.ok()) {
        m_empty->setText(status.message);
        return;
    }
    // 新任务独占取消标记。工作线程按值捕获快照，完全不访问窗口和控制器。
    // 即使旧任务已计算完但信号尚在排队，令牌不匹配也不能覆盖新的查询。
    m_budget.cancelled = std::make_shared<std::atomic_bool>(false);
    m_cancel->show();
    auto input = query();
    const auto mode = TransferSortMode(m_sort->currentData().toInt());
    using Reply = QPair<ServiceResult,TransferSearchResults>;
    auto *watcher = new QFutureWatcher<Reply>(this);
    connect(watcher,&QFutureWatcher<Reply>::finished,this,
            [this,watcher,token=m_budget.cancelled,revision=snapshot.revision] {
        watcher->deleteLater();
        if (m_budget.cancelled != token) return;
        m_budget.cancelled.reset();
        m_cancel->hide();
        if (m_controller.revision() != revision) { search(); return; }
        auto reply = watcher->result();
        if (!reply.first.ok()) {
            m_summary->setText("无法查询");
            m_empty->setText(reply.first.message);
            return;
        }
        m_data = std::move(reply.second);
        render();
    });
    watcher->setFuture(QtConcurrent::run([snapshot=std::move(snapshot),input,mode] {
        TransferSearchResults data;
        auto status = TransferSearchService::searchSnapshot(snapshot,input,data,mode);
        return Reply{status,std::move(data)};
    }));
}

void TransferSearchDialog::render()
{
    if (m_data.completion == SearchCompletion::CANCELLED) {
        clearResults("已取消搜索");
        return;
    }
    const bool incomplete = m_data.completion == SearchCompletion::TRUNCATED;
    m_summary->setText(incomplete ? "搜索达到计算限制，当前结果为部分可行路线，可能未包含全局最优方案。"
        : m_data.limitReached ? QString("%1 条可行路线，排序后显示前 %2 条").arg(m_data.matchCount).arg(m_data.routes.size())
                              : QString("%1 条可行路线").arg(m_data.routes.size()));
    if (m_data.routes.isEmpty()) {
        m_empty->setText(incomplete ? "暂未找到路线，请缩小检索范围后重试。"
            : "没有符合条件的路线。请检查站点和日期，或调整席别、人数与换乘条件。");
        return;
    }
    m_empty->hide();
    showCards();
    m_results->show();
}

void TransferSearchDialog::showCards()
{
    auto *list = new QWidget;
    auto *group = new QButtonGroup(list);
    auto *stack = new QVBoxLayout(list);
    stack->setContentsMargins(0, 0, 4, 0);
    stack->setSpacing(10);
    stack->setSizeConstraint(QLayout::SetMinimumSize);
    for (int i = 0; i < m_data.routes.size(); ++i) {
        auto *item = card(m_data.routes.at(i), i);
        stack->addWidget(item);
        group->addButton(item, i);
    }
    stack->addStretch();
    m_cards->setWidget(list);
    // 辅助功能可直接改变选中状态而不发出 clicked。详情、金额和交易目标始终从同一选中项更新。
    connect(group, &QButtonGroup::idToggled, this, [this](int index, bool checked) {
        if (checked) showRoute(index);
    });
    group->button(0)->setChecked(true);
}

void TransferSearchDialog::showRoute(int index)
{
    if (auto *active = m_cards->findChild<QPushButton *>(QString("routeCard%1").arg(index)))
        m_cards->ensureWidgetVisible(active, 0, 4);
    m_selected = index;
    m_detailButton->setEnabled(true);
    const auto &route = m_data.routes.at(index);
    m_compare->setEnabled(m_data.routes.size()>1);
    m_book->setEnabled((m_writer || m_changeApp) && route.status==RouteStatus::AVAILABLE);
    m_queue->setEnabled(m_writer && m_writer->schedulerStatus().ok());
    if (m_passenger) m_queue->setVisible(m_inclusive->isChecked());
    m_queue->setText(route.status==RouteStatus::AVAILABLE ? "按偏好候补" : "整单候补");
    m_title->setText(QString("行程详情   /   方案 %1").arg(index + 1, 2, 10, QChar('0')));
    m_fare->setText(QString("%1   ·   %2 人合计 %3")
                        .arg(m_class->currentText()).arg(m_count->value()).arg(ticket::money(route.groupFare)));
    m_timeline->setWidget(new RouteTimeline(route, m_controller.settings().animationEnabled));
}
} // namespace rail::ui
