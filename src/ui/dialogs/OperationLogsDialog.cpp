// 仅展示已提交的修订，不允许编辑或删除日志。
#include "ui/dialogs/OperationLogsDialog.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include <QComboBox>
#include <QCheckBox>
#include <QDateTimeEdit>
#include "ui/dialogs/OrdersDialog.h"
#include "ui/dialogs/WaitlistDialog.h"
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rail::ui {
OperationLogsDialog::OperationLogsDialog(ApplicationController &app, QWidget *parent)
    : QDialog(parent), m_app(app), m_type(new QComboBox), m_sort(new QComboBox), m_key(new QLineEdit),
      m_table(new QTableWidget(0, 5)), m_detail(theme::label({}, "secondary"))
{
    setWindowTitle("操作日志");
    resize(1120, 660);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 22);
    root->setSpacing(16);
    auto *heading = new QHBoxLayout;
    heading->addWidget(theme::badge("log", tokens::cyan, 40));
    heading->addWidget(theme::label("操作日志", "heading"));
    heading->addStretch();
    heading->addWidget(theme::label(app.isDemo() ? "课程设计测试数据  ·  只读" : "本地票务记录  ·  只读", "chip"));
    root->addLayout(heading);
    auto *controls = new QHBoxLayout;
    m_key->setObjectName("logKeyword");
    m_key->setProperty("role", "ticketInput");
    m_key->setClearButtonEnabled(true);
    m_key->setPlaceholderText("完整订单号或候补编号");
    m_type->setObjectName("logType");
    m_type->addItem("全部业务", -1);
    for (int i = 0; i <= int(OperationType::Change); ++i)
        m_type->addItem(OperationLogService::description(OperationType(i)), i);
    m_sort->setObjectName("logSort");
    m_sort->addItems({"时间 · 最新优先", "时间 · 最早优先"});
    controls->addWidget(m_key, 1);
    controls->addWidget(m_type);
    controls->addWidget(m_sort);
    root->addLayout(controls);
    auto *dates=new QHBoxLayout;
    root->addLayout(dates);
    m_range=new QCheckBox("限定时段");
    m_range->setObjectName("limitLogs");
    dates->addWidget(m_range);
    m_from=new QDateTimeEdit(app.now().addDays(-7));
    m_to=new QDateTimeEdit(app.now().addSecs(1));
    for (auto *entry:{m_from,m_to}) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
        entry->setTimeZone(app.now().timeZone());
#endif
        entry->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
        entry->setCalendarPopup(true);entry->setEnabled(false);
        dates->addWidget(entry);
        connect(m_range,&QCheckBox::toggled,entry,&QWidget::setEnabled);
        connect(entry,&QDateTimeEdit::dateTimeChanged,this,&OperationLogsDialog::refresh);
    }
    connect(m_range,&QCheckBox::toggled,this,&OperationLogsDialog::refresh);
    dates->addStretch();
    auto *sync=new QPushButton("补齐日志副本");
    dates->addWidget(sync);
    connect(sync,&QPushButton::clicked,this,[this]{m_detail->setText(m_app.syncJournal().message);});
    connect(m_table,&QTableWidget::cellDoubleClicked,this,[this](int row,int col){
        auto r=m_records.at(row);
        if (!r.waitOrderID.isEmpty() && (col==3 || r.orderID.isEmpty())) WaitlistDialog(m_app,this,r.waitOrderID).exec();
        else if (!r.orderID.isEmpty()) {OrdersDialog dialog(m_app,this);dialog.selectOrder(r.orderID);dialog.exec();}
        refresh();
    });
    m_table->setObjectName("logRows");
    m_table->setHorizontalHeaderLabels({"时间 / 修订", "业务", "正式订单", "候补编号", "结果"});
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->verticalHeader()->hide();
    m_table->verticalHeader()->setDefaultSectionSize(54);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_table->setShowGrid(false);
    m_table->setAlternatingRowColors(true);
    root->addWidget(m_table, 1);
    m_detail->setObjectName("logDetail");
    m_detail->setWordWrap(true);
    m_detail->setMinimumHeight(85);
    m_detail->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    root->addWidget(m_detail);
    connect(m_type, &QComboBox::currentIndexChanged, this, &OperationLogsDialog::refresh);
    connect(m_sort, &QComboBox::currentIndexChanged, this, &OperationLogsDialog::refresh);
    connect(m_key, &QLineEdit::textChanged, this, &OperationLogsDialog::refresh);
    connect(m_table, &QTableWidget::currentCellChanged, this, &OperationLogsDialog::details);
    connect(&app, &ApplicationController::recordsChanged,this,[this]{if (m_displayRevision!=m_app.revision()) refresh();});
    connect(&app, &ApplicationController::plansChanged,this,[this]{
        refresh();
    });
    connect(&app, &ApplicationController::waitlistChanged, this, &OperationLogsDialog::refresh);
    refresh();
}

void OperationLogsDialog::refresh()
{
    m_displayRevision=m_app.revision();
    m_table->setRowCount(0);
    std::optional<OperationType> type;
    if (m_type->currentIndex()) type = OperationType(m_type->currentData().toInt());
    m_records = m_app.logs(type, m_key->text(), !m_sort->currentIndex());
    if (m_range->isChecked()) {
        auto begin=m_from->dateTime(),end=m_to->dateTime();
        m_records.removeIf([&](const auto &entry){return entry.operationTime<begin || entry.operationTime>end;});
    }
    m_table->setRowCount(int(m_records.size()));
    for (int row = 0; row < m_records.size(); ++row) {
        const auto &r = m_records.at(row);
        const QStringList values{r.operationTime.toString("MM-dd  HH:mm:ss") + "\n修订 " + QString::number(r.revision),
            r.description, r.orderID, r.waitOrderID, r.success ? "成功" : "未兑现"};
        for (int c = 0; c < values.size(); ++c) {
            auto *cell = new QTableWidgetItem(values.at(c).isEmpty() ? "—" : values.at(c));
            if (c == 4) cell->setForeground(QColor(r.success ? tokens::success : tokens::error));
            cell->setTextAlignment(Qt::AlignCenter);
            m_table->setItem(row, c, cell);
        }
    }
    if (!m_records.isEmpty()) m_table->selectRow(0);
    details();
}

void OperationLogsDialog::details()
{
    int row = m_table->currentRow();
    if (row < 0 || row >= m_records.size()) { m_detail->setText("没有匹配的操作记录"); return; }
    const auto &r = m_records.at(row);
    m_detail->setText(QString("%1  条记录    /    %2    ·    %3    ·    修订 %4\n%5    ·    %6    ·    %7\n订单  %8     候补  %9")
        .arg(m_records.size()).arg(r.operationTime.toString(Qt::ISODateWithMs), r.logID).arg(r.revision)
        .arg(OperationLogService::code(r.operationType), r.description, r.success ? "成功" : "未兑现",
             r.orderID.isEmpty() ? "—" : r.orderID, r.waitOrderID.isEmpty() ? "—" : r.waitOrderID));
}
} // namespace rail::ui
