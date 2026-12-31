// 表格与侧栏通过行对应的值对象关联，维护动作只提交经服务检查的请求。
#include "ui/pages/TrainManagementPage.h"
#include "ui/dialogs/TrainEditorDialog.h"
#include "ui/Theme.h"
#include "infrastructure/ApplicationController.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QFileDialog>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
QString timeLabel(QDateTime t){return t.isValid()?t.toString("MM-dd HH:mm"):"—";}
QString load(const Train &train)
{
    qint64 used=0,total=0;
    for (const auto &s:train.seats) for (const auto &order:s.occupiedByOrderID) {
        ++total;
        if (!order.isEmpty()) ++used;
    }
    return total?QString::number(100.0*used/total,'f',1)+"%":"无座位";
}
QString summary(const Train &t)
{
    int capacity[3]={};
    for (const auto &seat:t.seats) ++capacity[int(seat.seatClass)];
    return QString("%1   ·   %2\n%3  →  %4\n%5 座    二等 %6  一等 %7  商务 %8")
        .arg(t.trainNumber,t.serviceDate.toString(Qt::ISODate),t.stations.first().stationName,t.stations.last().stationName)
        .arg(t.seats.size()).arg(capacity[0]).arg(capacity[1]).arg(capacity[2]);
}
QString describe(const Train &t)
{
    QStringList lines={t.runID,summary(t)};
    for (int i=0;i<t.stations.size();++i) {
        const auto &s=t.stations[i];
        lines<<QString("\n%1   到 %2   发 %3").arg(s.stationName,timeLabel(s.arrivalTime),timeLabel(s.departureTime));
        if (i>=t.segmentFares.size()) continue;
        QStringList prices;
        for (int k=0;k<3;++k) if (t.segmentFares[i].contains(SeatClass(k)))
            prices<<QStringList{"二等","一等","商务"}[k]+QString::number(t.segmentFares[i].value(SeatClass(k)));
        lines<<"  ↓  至下站（分）  "+prices.join("  ");
    }
    return lines.join("\n");
}
QPushButton *action(QString text,QString id)
{
    auto *button=new QPushButton(text);
    button->setAutoDefault(false);
    button->setObjectName(id);
    return button;
}
QPlainTextEdit *viewer(QString text)
{
    auto *box=new QPlainTextEdit(text);
    box->setReadOnly(true);
    box->setObjectName("planReview");
    return box;
}
}
bool confirmPlan(ApplicationController &app,const AdminRequest &request,QWidget *owner)
{
    AdminPreview preview;
    auto status=app.admin().preview(request,preview);
    QDialog dlg(owner);
    dlg.setObjectName("impact");
    dlg.setWindowTitle("影响预览");dlg.resize(960,610);
    auto *root=new QVBoxLayout(&dlg);
    root->addWidget(theme::label(QString("影响预览    /    %1 个运行实例    跳过 %2").arg(preview.affected.size()).arg(preview.skipped.size()),"heading"));
    auto *columns=new QHBoxLayout;
    root->addLayout(columns,1);
    for (bool before:{true,false}) {
        QStringList lines;
        for (const auto &t:before?preview.before:preview.after)
            if (preview.affected.contains(t.runID) || (before && request.source==t.runID)) lines<<describe(t);
        auto *side=new QVBoxLayout;
        side->addWidget(theme::label(before?"原运行计划":"候选计划","current"));
        side->addWidget(viewer(lines.isEmpty()?(before?"新增":"无保留计划"):lines.join("\n\n")));
        columns->addLayout(side);
    }
    auto ref=app.admin().references().value(request.source);
    root->addWidget(theme::label((request.action==AdminAction::Copy?"保留原车及全部引用。":"")+ref.reason(),"secondary"));
    auto *report=theme::label(status.ok()?"已通过    "+preview.checks.join("    ·    "):status.message,status.ok()?"current":"ticketError");
    report->setTextFormat(Qt::PlainText);report->setWordWrap(true);
    root->addWidget(report);
    auto *row=new QHBoxLayout;root->addLayout(row);
    auto *cancel=action("返回","back");
    auto *save=action(request.action==AdminAction::Remove?"确认删除":"确认提交","commitPlan");
    save->setEnabled(status.ok());save->setProperty("role","primary");row->addStretch();row->addWidget(cancel);row->addWidget(save);
    QObject::connect(cancel,&QPushButton::clicked,&dlg,&QDialog::reject);
    QObject::connect(save,&QPushButton::clicked,&dlg,[&]{
        save->setEnabled(false);
        auto saved=app.admin().commit(request,preview);
        if (saved.ok()) dlg.accept();
        else report->setText("未提交    "+saved.message);
    });
    return dlg.exec()==QDialog::Accepted;
}

TrainManagementPage::TrainManagementPage(ApplicationController &app,QWidget *parent)
    :QDialog(parent),m_app(app),m_grid(new QTableWidget),m_focus(theme::label({},"current")),
      m_summary(theme::label({},"secondary")),m_reason(theme::label({},"secondary")),m_status(theme::label({},"caption")),
      m_day(new QDateEdit(app.now().date())),m_limit(new QCheckBox("限定日期")),m_scope(new QComboBox)
{
    setObjectName("trainManagement");setWindowTitle("智能列车运营维护中心");resize(1310,795);
    auto *root=new QVBoxLayout(this);
    root->setContentsMargins(22,18,22,18);root->setSpacing(14);
    auto *head=new QHBoxLayout;
    root->addLayout(head);
    head->addWidget(theme::label("运行计划    /    运营维护中心","heading"));head->addStretch();
    auto *history=action("维护日志","maintenance");
    auto *add=action("＋  新建车次","newPlan");add->setProperty("role","primary");
    head->addWidget(history);head->addWidget(add);
    auto *filter=new QHBoxLayout;root->addLayout(filter);
    auto field=[&](QString text,QString id){
        auto *entry=new QLineEdit;
        entry->setPlaceholderText(text); entry->setObjectName(id); entry->setProperty("role","ticketInput");
        filter->addWidget(entry,1);
        connect(entry,&QLineEdit::textChanged,this,&TrainManagementPage::refresh);
        return entry;
    };
    m_id=field("运行编号","filterID");m_number=field("车次号","filterNumber");
    m_from=field("始发站","filterFrom");m_to=field("终到站","filterTo");
    m_day->setCalendarPopup(true);m_day->setDisplayFormat("yyyy-MM-dd");m_day->setEnabled(false);
    filter->addWidget(m_limit);filter->addWidget(m_day);
    connect(m_limit,&QCheckBox::toggled,m_day,&QWidget::setEnabled);
    connect(m_limit,&QCheckBox::toggled,this,&TrainManagementPage::refresh);
    connect(m_day,&QDateEdit::dateChanged,this,&TrainManagementPage::refresh);
    auto *body=new QHBoxLayout;
    root->addLayout(body,1);
    QStringList labels={"车次","运行日期","始发站","终到站","发车","到达","维护","站数","座位","区间客座率","活动订单","等待候补","运行编号"};
    m_grid->setObjectName("plans");m_grid->setColumnCount(int(labels.size()));m_grid->setHorizontalHeaderLabels(labels);
    m_grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_grid->setSelectionBehavior(QAbstractItemView::SelectRows);m_grid->setSelectionMode(QAbstractItemView::SingleSelection);
    m_grid->verticalHeader()->hide();m_grid->verticalHeader()->setDefaultSectionSize(44);
    m_grid->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_grid->horizontalHeader()->setMinimumSectionSize(80);
    m_grid->setShowGrid(false);m_grid->setAlternatingRowColors(true);
    m_grid->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    body->addWidget(m_grid,1);
    auto *card=new QFrame;card->setProperty("role","card");card->setFixedWidth(290);
    auto *side=new QVBoxLayout(card);
    side->addWidget(theme::label("运行实例    /    详情","caption"));
    for (auto *label:{m_focus,m_summary,m_reason}) {
        label->setWordWrap(true);label->setTextFormat(Qt::PlainText);side->addWidget(label);
    }
    side->addStretch();
    m_edit=action("编辑","editPlan");m_copy=action("复制","copyPlan");m_open=action("查看线路与编组","openPlan");
    m_delete=action("删除运行实例","removePlan");
    auto *pair=new QHBoxLayout;
    side->addWidget(m_open);side->addLayout(pair);pair->addWidget(m_edit);pair->addWidget(m_copy);side->addWidget(m_delete);
    body->addWidget(card);
    auto *foot=new QHBoxLayout;
    root->addLayout(foot);m_status->setWordWrap(true);m_status->setTextFormat(Qt::PlainText);
    foot->addWidget(m_status,1);
    m_scope->addItems({"当前选中","筛选结果","全部车次"});
    auto *read=action("导入 JSON","importPlans"),*write=action("导出 JSON","exportPlans");
    foot->addWidget(read);foot->addWidget(m_scope);foot->addWidget(write);
    connect(read,&QPushButton::clicked,this,&TrainManagementPage::importFile);
    connect(write,&QPushButton::clicked,this,&TrainManagementPage::exportFile);
    connect(history,&QPushButton::clicked,this,&TrainManagementPage::journal);
    connect(add,&QPushButton::clicked,this,[this]{inspect(AdminAction::Create);});
    connect(m_edit,&QPushButton::clicked,this,[this]{inspect(AdminAction::Edit);});
    connect(m_copy,&QPushButton::clicked,this,[this]{inspect(AdminAction::Copy);});
    connect(m_delete,&QPushButton::clicked,this,[this]{inspect(AdminAction::Remove);});
    connect(m_open,&QPushButton::clicked,this,[this]{inspect(AdminAction::Edit,true);});
    connect(m_grid,&QTableWidget::cellDoubleClicked,m_open,&QPushButton::click);
    connect(m_grid,&QTableWidget::itemSelectionChanged,this,&TrainManagementPage::select);
    connect(&app,&ApplicationController::recordsChanged,this,&TrainManagementPage::refresh);
    connect(&app,&ApplicationController::plansChanged,this,&TrainManagementPage::refresh);
    refresh();
}

void TrainManagementPage::refresh()
{
    m_runs=m_app.admin().list({m_id->text(),m_number->text(),m_from->text(),m_to->text(),m_limit->isChecked()?m_day->date():QDate()});
    m_refs=m_app.admin().references();
    QSignalBlocker block(m_grid);
    m_grid->setRowCount(int(m_runs.size()));
    for (int i=0;i<m_runs.size();++i) {
        const auto &t=m_runs.at(i);
        const auto ref=m_refs.value(t.runID);
        auto &a=t.stations.first(),&b=t.stations.last();
        QStringList values={t.trainNumber,t.serviceDate.toString(Qt::ISODate),a.stationName,b.stationName,timeLabel(a.departureTime),
            timeLabel(b.arrivalTime),ref.canEdit()?"开放":"锁定",QString::number(t.stations.size()),QString::number(t.seats.size()),
            load(t),QString::number(ref.activeOrderCount),QString::number(ref.waitingWaitOrderCount),t.runID};
        for (int j=0;j<values.size();++j) {
            auto *item=new QTableWidgetItem(values[j]);
            if (j==0 || j==6) item->setForeground(QColor(j==6 && !ref.canEdit()?tokens::warning:tokens::cyan));
            m_grid->setItem(i,j,item);
        }
    }
    m_status->setText(m_runs.isEmpty()?"无匹配运行计划。可清空筛选、新建或导入。":QString("共 %1 趟    ·    双击查看线路，横向滚动查看客座率与引用").arg(m_runs.size()));
    if (!m_runs.isEmpty()) m_grid->selectRow(0);
    select();
}
void TrainManagementPage::select()
{
    int row=m_grid->currentRow();
    bool valid=row>=0 && row<m_runs.size();
    Train t=valid?m_runs.at(row):Train{};
    auto ref=m_refs.value(t.runID);
    m_focus->setToolTip(t.runID);
    m_focus->setText(valid?m_focus->fontMetrics().elidedText(t.runID,Qt::ElideMiddle,253):"未选中");
    m_summary->setText(valid?summary(t)+QString("\n平均区间客座率    %1").arg(load(t)):"");
    m_reason->setText(valid?ref.reason():"");
    m_edit->setEnabled(valid && ref.canEdit());m_delete->setEnabled(valid && ref.canDelete());
    m_open->setEnabled(valid);m_copy->setEnabled(valid);
}
void TrainManagementPage::inspect(AdminAction action,bool locked)
{
    Train t;
    if (action!=AdminAction::Create) {
        int row=m_grid->currentRow();
        if (row<0 || row>=m_runs.size()) return;
        t=m_runs.at(row);
    }
    if (action==AdminAction::Remove) confirmPlan(m_app,{action,t.runID,{}},this);
    else TrainEditorDialog(m_app,action,t,this,locked).exec();
}
void TrainManagementPage::importFile()
{
    auto path=QFileDialog::getOpenFileName(this,"导入运行计划",{},"JSON (*.json)");
    if (path.isEmpty()) return;
    AdminRequest request;
    auto status=m_app.admin().readImport(path,request);
    if (!status.ok()) {m_status->setText(status.message);return;}
    QSet<QString> existing;
    for (const auto &t:m_app.admin().list()) existing.insert(t.runID);
    QStringList conflicts;
    for (const auto &t:request.definitions) if (existing.contains(t.runID)) conflicts<<t.runID;
    if (!conflicts.isEmpty()) {
        if (QMessageBox::question(this,"编号冲突","以下实例已存在，是否跳过并只预览其余计划？\n"+conflicts.join("、"),
                                 QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
        request.skipConflicts=true;
    }
    confirmPlan(m_app,request,this);
}
void TrainManagementPage::exportFile()
{
    auto path=QFileDialog::getSaveFileName(this,"导出静态运行计划","plans.json","JSON (*.json)");
    if (path.isEmpty()) return;
    QStringList ids;
    if (!m_scope->currentIndex() && m_grid->currentRow()>=0) ids<<m_runs.at(m_grid->currentRow()).runID;
    else if (m_scope->currentIndex()) for (const auto &t:m_scope->currentIndex()==1?m_runs:m_app.admin().list()) ids<<t.runID;
    auto status=m_app.admin().exportRuns(path,ids);
    m_status->setText(status.ok()?"已导出 "+path:status.message);
}
void TrainManagementPage::journal()
{
    QJsonArray entries;
    auto status=m_app.admin().history(entries);
    if (!status.ok()) {m_status->setText(status.message);return;}
    QStringList lines;
    for (auto entry:entries) {
        const auto o=entry.toObject();
        lines.prepend(o["time"].toString()+"    "+o["action"].toString()+"    "+o["runs"].toVariant().toStringList().join("、"));
    }
    QDialog dlg(this);dlg.resize(800,500);dlg.setWindowTitle("运行计划维护日志");
    auto *column=new QVBoxLayout(&dlg);column->addWidget(viewer(lines.isEmpty()?"暂无维护记录":lines.join("\n")));
    dlg.exec();
}
}
