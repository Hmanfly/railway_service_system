// 订单核验后才显示旅客行程。预览和已提交投影分开获取，动画只在服务确认成功后启动。
#include "ui/dialogs/RefundDialog.h"
#include "TicketText.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "ui/widgets/IntervalStrip.h"
#include "ui/widgets/InventoryMatrix.h"
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QUuid>
#include <QVariantAnimation>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
QLabel *line(const QString &text, const char *role = "secondary")
{
    auto *label = theme::label(text, role);
    label->setWordWrap(true);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    return label;
}

QString currentSeats(int count)
{
    return QString("当前余票   %1 张").arg(count);
}
} // namespace

RefundDialog::RefundDialog(ApplicationController &controller, const QString &orderID, QWidget *parent, bool passenger)
    : QDialog(parent), m_passenger(passenger), m_controller(controller), m_request{orderID, {}, QUuid::createUuid().toString(QUuid::Id128)},
      m_phone(new QLineEdit), m_pages(new QStackedWidget), m_card(new QScrollArea),
      m_leg(new QComboBox), m_view(new QComboBox), m_count(theme::label({}, "ticketPrice")),
      m_caption(theme::label({}, "caption")), m_strip(new IntervalStrip), m_matrix(new InventoryMatrix),
      m_confirm(new QCheckBox("我已核对全部乘客与行程，同意整单退票")),
      m_error(theme::label({}, "ticketError")), m_back(new QPushButton), m_next(new QPushButton)
{
    setObjectName("refundDialog");
    setWindowTitle("整单退票 · Aurora Rail");
    setMinimumSize(passenger ? 680 : 960, 560);
    resize(passenger ? 740 : 1120, 640);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 18, 24, 18);
    root->setSpacing(tokens::medium);
    auto *header = new QHBoxLayout;
    header->addWidget(theme::badge("refund", tokens::cyan, 38));
    header->addWidget(theme::label("整单退票", "heading"));
    header->addStretch();
    header->addWidget(theme::label(controller.isDemo() ? "课程设计测试数据   ·   模拟退款" : "本地订单   ·   模拟退款", "chip"));
    root->addLayout(header);
    auto *steps = new QHBoxLayout;
    for (const char *name : {"01    订单核验", passenger ? "02    确认退款" : "02    退款与库存预览", "03    电子退票凭证"}) {
        auto *label = theme::label(name, "bookingStep");
        label->setAlignment(Qt::AlignCenter);
        m_steps.append(label);
        steps->addWidget(label, 1);
    }
    root->addLayout(steps);
    m_pages->addWidget(identityPage());
    m_pages->addWidget(impactPage());
    root->addWidget(m_pages, 1);

    m_error->setObjectName("refundError");
    m_error->setWordWrap(true);
    root->addWidget(m_error);
    auto *actions = new QHBoxLayout;
    m_confirm->setObjectName("refundConsent");
    m_next->setObjectName("refundNext");
    m_back->setObjectName("refundBack");
    m_next->setProperty("role", "primary");
    m_back->setProperty("role", "outline");
    actions->addWidget(m_confirm);
    actions->addStretch();
    actions->addWidget(m_back);
    actions->addWidget(m_next);
    root->addLayout(actions);
    connect(m_confirm, &QCheckBox::toggled, m_next, &QPushButton::setEnabled);
    connect(m_next, &QPushButton::clicked, this, &RefundDialog::advance);
    connect(m_back, &QPushButton::clicked, this, [this] {
        if (!m_step) reject();
        else showStep(0);
    });
    showStep(0);
}

QWidget *RefundDialog::identityPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    auto *panel = new QFrame;
    panel->setObjectName("ticketCard");
    panel->setMinimumWidth(530);
    auto *fields = new QVBoxLayout(panel);
    fields->setContentsMargins(32, 26, 32, 28);
    fields->setSpacing(tokens::medium);
    fields->addWidget(theme::label("AURORA RAIL    /    REFUND", "eyebrow"));
    fields->addWidget(theme::label("核对购票时的联系手机号", "heading"));
    fields->addWidget(line("原订单号    " + m_request.orderID));
    m_phone->setObjectName("refundPhone");
    m_phone->setProperty("role", "ticketInput");
    m_phone->setPlaceholderText("输入 11 位联系手机号");
    m_phone->setAccessibleName("联系手机号");
    fields->addWidget(m_phone);
    fields->addWidget(line("首段发车前可退全部乘客的全部行程。按当前成交额模拟退款，免手续费。", "caption"));
    fields->addWidget(line("确认前原票仍然有效。", "caption"));
    layout->addWidget(panel, 0, Qt::AlignCenter);
    connect(m_phone, &QLineEdit::textChanged, m_error, &QLabel::hide);
    return page;
}

QWidget *RefundDialog::impactPage()
{
    auto *page = new QWidget;
    auto *columns = new QHBoxLayout(page);
    columns->setContentsMargins(0, 0, 0, 0);
    columns->setSpacing(tokens::gap);
    m_card->setWidgetResizable(true);
    m_card->setFrameShape(QFrame::NoFrame);
    m_card->setMinimumWidth(352);
    columns->addWidget(m_card, 3);
    auto *inventory = new QWidget;
    auto *right = new QVBoxLayout(inventory);
    right->setContentsMargins(0,0,0,0);
    right->setSpacing(8);
    auto *choice = new QHBoxLayout;
    m_leg->setObjectName("refundLeg");
    m_leg->setAccessibleName("切换行程");
    m_leg->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_view->setObjectName("refundView");
    m_view->setAccessibleName("库存时点");
    m_view->addItems({"当前真实库存", "预计退票后（未提交）"});
    choice->addWidget(m_leg, 1);
    choice->addWidget(m_view);
    right->addLayout(choice);
    right->addWidget(m_strip);
    auto *stats = new QHBoxLayout;
    m_count->setObjectName("refundAvailability");
    stats->addWidget(m_count);
    stats->addStretch();
    stats->addWidget(m_caption);
    right->addLayout(stats);
    m_matrix->setObjectName("refundMatrix");
    right->addWidget(m_matrix, 1);
    columns->addWidget(inventory, 7);
    if (m_passenger) inventory->hide();
    connect(m_leg, &QComboBox::currentIndexChanged, this, &RefundDialog::displayLeg);
    connect(m_view, &QComboBox::currentIndexChanged, this, &RefundDialog::displayLeg);
    return page;
}

void RefundDialog::showStep(int step)
{
    m_step = step;
    m_pages->setCurrentIndex(step == 0 ? 0 : 1);
    m_back->setVisible(step < 2);
    m_back->setText(step == 0 ? "取消" : "返回核验");
    m_confirm->setVisible(step == 1);
    m_confirm->setChecked(false);
    m_next->setEnabled(step != 1);
    m_next->setText(step == 0 ? "核验并预览" : step == 1 ? "确认整单退票" : "返回订单");
    m_next->setDefault(step != 1);
    m_error->hide();
    for (int i = 0; i < m_steps.size(); ++i) {
        auto *label = m_steps.at(i);
        label->setProperty("phase", i == step ? "current" : i < step ? "done" : "later");
        label->style()->unpolish(label);
        label->style()->polish(label);
    }
    if (step == 0) {
        m_phone->selectAll();
        m_phone->setFocus();
        return;
    }
    if (m_passenger) { showCard(); return; }
    if (step == 1) {
        const QSignalBlocker block(m_leg);
        m_leg->clear();
        for (const auto &impact : m_preview.impacts) {
            const auto &view = impact.before;
            m_leg->addItem(QString("第 %1 段    %2    %3 → %4    ·    %5").arg(m_leg->count() + 1)
                .arg(view.trainNumber, view.stations.at(view.fromIndex), view.stations.at(view.toIndex),
                     ticket::type(view.seatClass)));
        }
        m_view->setCurrentIndex(0);
        m_leg->setFocus();
    }
    m_view->setVisible(step == 1);
    showCard();
    displayLeg();
}

// 凭证从返回的退款记录取金额、编号及时间。另列原始成交金额与全部行程，长订单可滚动。
void RefundDialog::showCard()
{
    const auto &order = m_preview.original;
    const bool done = m_result.success;
    auto *card = new QFrame;
    card->setObjectName("refundCard");
    auto *lines = new QVBoxLayout(card);
    lines->setContentsMargins(19, 18, 19, 18);
    lines->setSpacing(7);
    lines->addWidget(theme::label(done ? "REFUND   /   已退票" : "REFUND   /   待确认", "eyebrow"));
    lines->addWidget(line(done ? "模拟退款金额" : "预计模拟退款   ·   免手续费", "secondary"));
    lines->addWidget(line(ticket::money(done ? m_result.record.refundAmount : m_preview.refundAmount), "value"));
    lines->addWidget(line(QString("当前成交额  %1   ·   %2 人   ·   %3 段")
        .arg(ticket::money(order.totalAmount)).arg(order.ticketCount).arg(order.legs.size())));
    auto *rule = new QFrame;
    rule->setObjectName("refundRule");
    rule->setFixedHeight(2);
    lines->addWidget(rule);
    lines->addWidget(line("原订单号", "caption"));
    lines->addWidget(line(order.orderID, "metric"));
    if (done) {
        lines->addWidget(line("电子退票凭证    ·    " + m_result.record.refundTime.toString("yyyy-MM-dd HH:mm:ss"), "caption"));
        auto *receipt = line(m_result.record.refundID, "status");
        receipt->setObjectName("refundReceipt");
        lines->addWidget(receipt);
    }
    const auto text = done ? "已释放 %1 个座位区间" : "预计释放 %1 个座位区间";
    if (!m_passenger) lines->addWidget(line(QString(text).arg(m_preview.releasedCells), done ? "released" : "pending"));
    for (const auto &leg : order.legs) {
        const auto info = m_controller.bookings().describe(leg);
        lines->addWidget(line(info.number + "    " + info.from.stationName + " → " + info.to.stationName, "current"));
        lines->addWidget(line(info.from.departureTime.toString("MM-dd  HH:mm") + "    ·    " + ticket::type(leg.seatClass), "caption"));
        for (int i = 0; i < order.ticketCount; ++i)
            lines->addWidget(line(order.passengerNames.at(i) + "    ·    " + leg.seatIDs.at(i)));
    }
    lines->addStretch();
    lines->addWidget(line(done ? "凭证已保存至订单历史" : "订单仍有效，预览不会释放座位", "caption"));
    m_card->setWidget(card);
}

void RefundDialog::displayLeg()
{
    const int index = m_leg->currentIndex();
    if (index < 0 || index >= m_preview.impacts.size()) return;
    const auto &impact = m_preview.impacts.at(index);
    const auto &before = impact.before;
    const auto &leg = m_preview.original.legs.at(index);
    m_strip->setInterval(before.stations, leg.fromIndex, leg.toIndex);
    using Phase = InventoryMatrix::Phase;
    if (m_result.success) {
        // 提交后重新查正式库存。刷新失败时保留凭证，不能将预测矩阵当成正式结果。
        SeatInventoryView live;
        const auto result = m_controller.inventory(leg.runID, leg.fromIndex, leg.toIndex, leg.seatClass, live);
        if (!result.ok()) {
            m_matrix->setRowCount(0);
            m_caption->clear();
            m_count->setText("库存需重新加载");
            m_count->setToolTip(result.message);
            return;
        }
        m_matrix->display(live, Phase::Committed, leg.seatIDs);
        m_count->setText(currentSeats(live.availableSeatCount));
        m_caption->setText(QString("已提交    ·    退票前 %1 张").arg(before.availableSeatCount));
        if (m_animate) {
            m_animate = false;
            theme::reveal(m_matrix->viewport(),true);
            animateReceipt(before.availableSeatCount, live.availableSeatCount);
        }
        return;
    }
    const bool projected = m_view->currentIndex() == 1;
    m_matrix->display(projected ? impact.after : before, projected ? Phase::Projected : Phase::Pending, leg.seatIDs);
    m_count->setText(QString("区间余票   %1 → %2 张").arg(before.availableSeatCount).arg(impact.after.availableSeatCount));
    m_caption->setText(projected ? "预计空闲仅供预览，尚未提交" : "待释放为本单，编号占用为其他订单");
}

// 只过渡已经确认的数值。换段立即停止，不能把前一段的数字写入后一段。
void RefundDialog::animateReceipt(int before, int after)
{
    auto *animation = new QVariantAnimation(this);
    animation->setObjectName("refundAnimation");
    animation->setDuration(tokens::transitionMs);
    animation->setStartValue(before);
    animation->setEndValue(after);
    connect(animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_count->setText(currentSeats(value.toInt()));
    });
    connect(m_leg, &QComboBox::currentIndexChanged, animation, &QVariantAnimation::stop);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

void RefundDialog::advance()
{
    if (m_step == 2) {
        accept();
        return;
    }
    m_next->setEnabled(false);
    const bool preview = m_step == 0;
    if (preview) m_request.phoneNumber = m_phone->text();
    auto service = m_controller.refunds();
    const auto status = preview ? service.previewRefund(m_request, m_preview)
                                : service.refundOrder(m_request, m_result, &m_preview.confirmation);
    if (!status.ok()) {
        m_error->setText((preview ? "核验失败，" : "未退票，") + status.message);
        m_error->show();
        m_next->setEnabled(true);
        return;
    }
    m_animate = m_result.success && !m_result.duplicate && m_controller.settings().animationEnabled;
    showStep(preview ? 1 : 2);
}
} // namespace rail::ui
