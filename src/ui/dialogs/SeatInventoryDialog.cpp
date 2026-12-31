// 将控制器交付的座位投影显示为分区间矩阵。颜色、文字和局部占用编号共同表达状态。
#include "ui/dialogs/SeatInventoryDialog.h"

#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "ui/widgets/IntervalStrip.h"

#include <QComboBox>
#include "ui/widgets/InventoryMatrix.h"
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace rail::ui {
SeatInventoryDialog::SeatInventoryDialog(const ApplicationController &controller,
                                         const SeatInventoryView &initial, QWidget *parent)
    : QDialog(parent), m_controller(controller), m_runID(initial.runID), m_stations(initial.stations),
      m_from(new QComboBox), m_to(new QComboBox), m_class(new QComboBox),
      m_count(theme::label({}, "current")), m_strip(new IntervalStrip), m_matrix(new InventoryMatrix)
{
    setObjectName("inventoryDialog");
    setWindowTitle("区间库存 · " + initial.trainNumber);
    resize(1060, 696);
    setMinimumSize(890, 500);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(tokens::large, tokens::large, tokens::large, tokens::gap);
    layout->setSpacing(tokens::medium);
    auto *heading = new QHBoxLayout;
    heading->addWidget(theme::badge("seat", tokens::cyan, 36));
    heading->addWidget(theme::label(initial.trainNumber + "  ·  区间库存", "heading"));
    heading->addWidget(theme::label(initial.runID, "secondary"));
    heading->addStretch();
    auto *mode = theme::label(controller.isDemo() ? "课程设计测试数据  ·  只读" : "库存快照", "chip");
    heading->addWidget(mode);
    layout->addLayout(heading);

    auto *inputs = new QHBoxLayout;
    m_from->setObjectName("inventoryFrom");
    m_to->setObjectName("inventoryTo");
    m_class->setObjectName("inventoryClass");
    m_count->setObjectName("inventoryCount");
    m_from->addItems(m_stations.mid(0, m_stations.size() - 1));
    m_from->setCurrentIndex(initial.fromIndex);
    populateDestinations(initial.toIndex);
    m_class->addItem("二等座", static_cast<int>(SeatClass::Second));
    m_class->addItem("一等座", static_cast<int>(SeatClass::First));
    m_class->addItem("商务座", static_cast<int>(SeatClass::Business));
    m_class->setCurrentIndex(m_class->findData(static_cast<int>(initial.seatClass)));
    const auto addField = [inputs](const QString &name, QComboBox *control) {
        control->setAccessibleName(name);
        inputs->addWidget(theme::label(name, "caption"));
        inputs->addWidget(control, 1);
        inputs->addSpacing(tokens::medium);
    };
    addField("出发站", m_from);
    addField("到达站", m_to);
    addField("席别", m_class);
    inputs->addWidget(m_count);
    layout->addLayout(inputs);

    auto *route = new QScrollArea;
    route->setWidgetResizable(true);
    route->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    route->setFrameShape(QFrame::NoFrame);
    m_strip->setMinimumWidth(100 * m_stations.size());
    route->setFixedHeight(m_strip->height() + (m_strip->minimumWidth() > 850 ? 18 : 0));
    route->setWidget(m_strip);
    layout->addWidget(route);
    m_matrix->setObjectName("inventoryMatrix");
    layout->addWidget(m_matrix, 1);
    auto *legend = new QHBoxLayout;
    legend->addWidget(theme::label("高亮列为乘车区间。占用编号仅在当前表内有效，相同编号属于同一订单。", "caption"));
    legend->addStretch();
    auto *close = new QPushButton("返回查询");
    connect(close, &QPushButton::clicked, this, &QDialog::accept);
    close->setObjectName("returnFromInventory");
    legend->addWidget(close);
    layout->addLayout(legend);
    connect(m_from, &QComboBox::currentIndexChanged, this, [this] {
        populateDestinations(m_to->currentData().toInt());
        refresh();
    });
    connect(m_to, &QComboBox::currentIndexChanged, this, &SeatInventoryDialog::refresh);
    connect(m_class, &QComboBox::currentIndexChanged, this, &SeatInventoryDialog::refresh);
    connect(&controller, &ApplicationController::recordsChanged,this,[this]{if (m_displayRevision!=m_controller.revision()) refresh();});
    connect(&controller, &ApplicationController::plansChanged,this,[this]{
        reject(); // 站序可能变化，请从新结果重新选择。

    });
    connect(&controller, &ApplicationController::waitlistChanged, this, &SeatInventoryDialog::refresh);
    render(initial);
}

void SeatInventoryDialog::populateDestinations(int preferred)
{
    const QSignalBlocker block(m_to);
    m_to->clear();
    for (int i = m_from->currentIndex() + 1; i < m_stations.size(); ++i)
        m_to->addItem(m_stations[i], i);
    m_to->setCurrentIndex(qMax(0, m_to->findData(preferred)));
}

void SeatInventoryDialog::refresh()
{
    m_displayRevision=m_controller.revision();
    SeatInventoryView view;
    const auto type = static_cast<SeatClass>(m_class->currentData().toInt());
    const auto result = m_controller.inventory(m_runID, m_from->currentIndex(),
                                               m_to->currentData().toInt(), type, view);
    if (!result.ok()) {
        m_matrix->setRowCount(0);
        m_count->setText(result.message);
        m_strip->setInterval({}, -1, -1);
        emit intervalChanged();
        return;
    }
    render(view);
    emit intervalChanged();
}

ServiceResult SeatInventoryDialog::offer(int count, TransferRoute &route) const
{
    return m_controller.directOffer(m_runID, m_from->currentIndex(), m_to->currentData().toInt(),
                                    SeatClass(m_class->currentData().toInt()), count, route);
}

void SeatInventoryDialog::render(const SeatInventoryView &view)
{
    m_count->setText(QString("全段可用  %1 / %2 席").arg(view.availableSeatCount).arg(view.rows.size()));
    m_strip->setInterval(view.stations, view.fromIndex, view.toIndex);
    m_matrix->display(view);
}

} // namespace rail::ui
