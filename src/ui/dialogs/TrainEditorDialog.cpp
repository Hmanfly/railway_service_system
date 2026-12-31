// 所见即候选。增删和换序使相邻站对变化时，清除受影响票价并要求重新填写。
#include "ui/dialogs/TrainEditorDialog.h"
#include "ui/widgets/PlanStrip.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "TicketText.h"
#include "../../infrastructure/JsonFile.h"
#include <QComboBox>
#include <QDateEdit>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace rail::ui {
namespace {
using Code=ServiceResult::Code;
QPushButton *button(QHBoxLayout *row,QString title,QString id)
{
    auto *item=new QPushButton(title);
    item->setAutoDefault(false); item->setObjectName(id); row->addWidget(item);
    return item;
}
QTableWidget *table(QString name,QStringList headers)
{
    auto *grid=new QTableWidget(0,int(headers.size()));
    grid->setObjectName(name);grid->setHorizontalHeaderLabels(headers);
    grid->setSelectionBehavior(QAbstractItemView::SelectRows);
    grid->setSelectionMode(QAbstractItemView::SingleSelection);
    grid->setAlternatingRowColors(true);
    grid->setShowGrid(false);
    grid->verticalHeader()->setDefaultSectionSize(38);
    grid->horizontalHeader()->setMinimumSectionSize(98);
    grid->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    return grid;
}
QString cell(QTableWidget *table,int row,int col)
{
    auto *item=table->item(row,col);
    return item?item->text().trimmed():QString();
}
void put(QTableWidget *table,int row,int col,const QString &value,bool editable=true)
{
    auto *item=new QTableWidgetItem(value);
    if (!editable) item->setFlags(item->flags()&~Qt::ItemIsEditable);
    item->setToolTip(value);
    table->setItem(row,col,item);
}
void strip(QVBoxLayout *layout,PlanStrip *view)
{
    auto *scroll=new QScrollArea;
    scroll->setWidgetResizable(true); scroll->setFixedHeight(130);
    scroll->setFrameShape(QFrame::NoFrame); scroll->setWidget(view);
    layout->addWidget(scroll);
}
QString stamp(QDateTime t)
{
    return json::encodeTime(t).toString();
}
bool parse(QString s,QDateTime &t)
{
    if (s.isEmpty()) {t={};return true;}
    if (s.size()==16 && s[10]==' ') s=s.left(10)+"T"+s.mid(11)+":00+08:00";
    return json::parseTime(s,t);
}
}
TrainEditorDialog::TrainEditorDialog(ApplicationController &app,AdminAction action,const Train &source,QWidget *parent,bool locked)
    :QDialog(parent),m_app(app),m_action(action),m_source(source),m_id(new QLineEdit),m_number(new QLineEdit),
      m_day(new QDateEdit),m_status(theme::label({},"secondary"))
{
    m_openedVersion=app.trainDigest();
    setObjectName("trainEditor"); resize(1280,820);
    setWindowTitle(locked?"运行实例详情":"运行计划编辑器");
    auto *root=new QVBoxLayout(this);
    auto *form=new QHBoxLayout;
    root->addLayout(form);
    form->addWidget(theme::label(windowTitle(),"heading"));
    m_id->setObjectName("runID");m_id->setPlaceholderText("唯一运行编号"); m_id->setProperty("role","ticketInput");
    m_number->setObjectName("trainNumber"); m_number->setPlaceholderText("车次号"); m_number->setProperty("role","ticketInput");
    m_number->setMaximumWidth(128);
    m_day->setCalendarPopup(true);m_day->setDisplayFormat("yyyy-MM-dd");m_day->setObjectName("serviceDate");
    m_previous=source.serviceDate.isValid()?source.serviceDate:app.now().date();
    m_day->setDate(m_previous);
    if (action==AdminAction::Copy) {
        Train copy;
        if (TrainAdminService::copyPlan(source,m_previous,copy).ok()) m_source=copy;
    }
    m_id->setText(m_source.runID);m_number->setText(source.trainNumber);
    m_id->setReadOnly(locked || action==AdminAction::Edit);
    m_number->setReadOnly(locked);m_day->setReadOnly(locked);
    form->addWidget(m_id,1);form->addWidget(m_number);form->addWidget(m_day);
    auto *pages=new QTabWidget;
    pages->setObjectName("editorTabs");
    pages->addTab(stationTab(),"01    运行线路与票价");
    pages->addTab(seatTab(),"02    车厢编组与座位");
    connect(pages,&QTabWidget::currentChanged,this,[this,pages](int){
        theme::reveal(pages->currentWidget(),m_app.settings().animationEnabled);
    });
    root->addWidget(pages,1);
    auto *foot=new QHBoxLayout;
    m_status->setObjectName("validation");m_status->setWordWrap(true);m_status->setTextFormat(Qt::PlainText);
    foot->addWidget(m_status,1);
    connect(button(foot,"关闭","closeEditor"),&QPushButton::clicked,this,&QDialog::reject);
    auto *save=button(foot,"校验与预览","reviewPlan");save->setProperty("role","primary");
    save->setVisible(!locked);
    connect(save,&QPushButton::clicked,this,&TrainEditorDialog::submit);
    root->addLayout(foot);
    m_source.runID=source.runID;
    if (locked) {
        for (auto *b:pages->findChildren<QPushButton *>()) b->hide();
        for (auto *grid:{m_stops,m_seats}) grid->setEditTriggers(QAbstractItemView::NoEditTriggers);
        m_type->setEnabled(false);m_rows->setEnabled(false);
        m_status->setText(app.admin().references().value(source.runID).reason());
    } else m_status->setText("仅编辑候选计划。通过校验后核对影响，再确认写入。");
    connect(m_day,&QDateEdit::dateChanged,this,[this](QDate date){
        auto days=m_previous.daysTo(date);
        m_previous=date;
        QSignalBlocker guard(m_stops);
        for (int i=0;i<m_stops->rowCount();++i) for (int col:{1,2}) {
            QDateTime t;
            if (parse(cell(m_stops,i,col),t) && t.isValid()) put(m_stops,i,col,stamp(t.addDays(days)));
        }
        showStops();
    });
}

QWidget *TrainEditorDialog::stationTab()
{
    auto *page=new QWidget;
    auto *column=new QVBoxLayout(page);
    m_line=new PlanStrip(m_app.settings().animationEnabled);
    m_line->setObjectName("planStrip");strip(column,m_line);
    auto *row=new QHBoxLayout;
    column->addLayout(row);
    const QStringList actions={"新增站点","删除站点","上移","下移"};
    for (int op=0;op<4;++op)
        connect(button(row,actions[op],"stop"+QString::number(op)),&QPushButton::clicked,this,[this,op]{changeStops(op);});
    row->addStretch();
    column->addWidget(theme::label("时间可填 yyyy-MM-dd HH:mm（北京时间）或 ISO 8601。每行填至下一站的票价，单位为分。末站票价留空。","caption"));
    m_stops=table("stopData",{"站名","到站","发车","二等 / 分","一等 / 分","商务 / 分","至下站"});
    for (int c:{1,2}) {
        m_stops->horizontalHeader()->setSectionResizeMode(c,QHeaderView::Interactive);
        m_stops->setColumnWidth(c,254);
    }
    column->addWidget(m_stops,1);
    m_stops->setRowCount(qMax(2,int(m_source.stations.size())));
    for (int i=0;i<m_source.stations.size();++i) {
        auto &s=m_source.stations.at(i);
        put(m_stops,i,0,s.stationName);put(m_stops,i,1,stamp(s.arrivalTime));put(m_stops,i,2,stamp(s.departureTime));
        if (i<m_source.segmentFares.size())
            for (auto [type,price]:m_source.segmentFares.at(i).asKeyValueRange()) put(m_stops,i,3+int(type),QString::number(price));
    }
    connect(m_line,&PlanStrip::picked,m_stops,&QTableWidget::selectRow);
    connect(m_stops,&QTableWidget::itemChanged,this,&TrainEditorDialog::showStops);
    showStops();
    return page;
}

void TrainEditorDialog::changeStops(int op)
{
    int n=m_stops->rowCount(),i=m_stops->currentRow();
    if (op && i<0) return;
    QSignalBlocker block(m_stops);
    int first=i,last=i;
    if (!op) {
        i=i<0?n:i+1;
        m_stops->insertRow(i);
        first=i-1;last=i;
    } else if (op==1) {
        if (n<=2) {m_status->setText("请至少保留两站");return;}
        m_stops->removeRow(i); first=last=i-1;
    } else {
        int j=i+(op==2?-1:1);
        if (j<0 || j>=n) return;
        for (int c=0;c<3;++c) {
            auto *item=m_stops->takeItem(i,c);
            m_stops->setItem(i,c,m_stops->takeItem(j,c));
            m_stops->setItem(j,c,item);
        }
        first=qMin(i,j)-1;last=qMax(i,j);i=j;
    }
    for (int r=qMax(0,first);r<=last && r<m_stops->rowCount();++r)
        for (int c=3;c<6;++c) put(m_stops,r,c,{});
    m_stops->selectRow(qMin(i,m_stops->rowCount()-1));
    m_status->setText("相邻站对已变，受影响票价已清空，请核对时刻后重填。");
    showStops();
}

void TrainEditorDialog::showStops()
{
    QSignalBlocker block(m_stops);
    Train t;
    for (int i=0;i<m_stops->rowCount();++i) {
        StationStop s;
        s.stationName=cell(m_stops,i,0);
        parse(cell(m_stops,i,1),s.arrivalTime);parse(cell(m_stops,i,2),s.departureTime);
        t.stations.append(s);
        if (i) {
            auto prev=t.stations.at(i-1).departureTime;
            qint64 seconds=prev.secsTo(s.arrivalTime);
            put(m_stops,i-1,6,seconds>0?ticket::elapsed(seconds*1000):"待核对",false);
        }
        QMap<SeatClass,Money> fares;
        for (int j=0;j<3;++j) if (auto v=cell(m_stops,i,j+3).toLongLong();v>0) fares[SeatClass(j)]=v;
        if (i+1<m_stops->rowCount()) t.segmentFares.append(fares);
    }
    put(m_stops,m_stops->rowCount()-1,6,"终到",false);
    m_line->route(t);
}

ServiceResult TrainEditorDialog::collect(Train &t) const
{
    t.runID=m_id->text().trimmed();t.trainNumber=m_number->text().trimmed();t.serviceDate=m_day->date();
    for (int i=0;i<m_stops->rowCount();++i) {
        StationStop s;
        s.stationName=cell(m_stops,i,0);
        if (s.stationName.isEmpty()) return {Code::InvalidData,QString("请填写第 %1 站名称").arg(i+1)};
        if (!parse(cell(m_stops,i,1),s.arrivalTime) || !parse(cell(m_stops,i,2),s.departureTime))
            return {Code::InvalidData,QString("第 %1 站时间格式无效").arg(i+1)};
        t.stations.append(s);
        QMap<SeatClass,Money> fares;
        for (int j=0;j<3;++j) {
            auto price=cell(m_stops,i,j+3);
            if (price.isEmpty()) continue;
            if (i==m_stops->rowCount()-1) return {Code::InvalidData,"请清空末站票价"};
            bool ok=false;
            auto cents=price.toLongLong(&ok);
            if (!ok || cents<=0) return {Code::InvalidData,"票价须为正整数分"};
            fares[SeatClass(j)]=cents;
        }
        if (i+1<m_stops->rowCount()) t.segmentFares.append(fares);
    }
    return readSeats(t);
}

void TrainEditorDialog::submit()
{
    if (m_openedVersion!=m_app.trainDigest()) {
        m_status->setText("编辑期间运行计划已更改，请关闭后重新选择");
        return;
    }
    Train t;
    if (auto result=collect(t); !result.ok()) {m_status->setText(result.message);return;}
    if (confirmPlan(m_app,{m_action,m_source.runID,{t}},this)) accept();
}

QWidget *TrainEditorDialog::seatTab()
{
    auto *page=new QWidget;
    auto *column=new QVBoxLayout(page);
    m_formation=new PlanStrip;
    m_formation->setObjectName("formation");
    strip(column,m_formation);
    auto *row=new QHBoxLayout;
    column->addLayout(row);
    auto number=[&](QString id,int max,int value){
        auto *input=new QSpinBox;
        input->setObjectName(id);input->setRange(1,max);input->setValue(value);
        row->addWidget(input);return input;
    };
    m_car=number("carriage",INT_MAX,1);m_car->setPrefix("车厢 ");
    m_type=new QComboBox;m_type->addItems({"二等座","一等座","商务座"});row->addWidget(m_type);
    m_rows=number("rows",200,1);m_rows->setSuffix(" 排");
    auto *generate=button(row,"生成车厢","generate");
    auto *remove=button(row,"移除车厢","removeCar");
    auto *drop=button(row,"移除选座","removeSeat");
    m_capacity=theme::label({},"current");column->addWidget(m_capacity);
    auto *pair=new QHBoxLayout;
    m_seats=table("seats",{"车厢","排","列","席别","位置","座位编号"});
    m_map=table("layout",{});
    m_map->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_map->horizontalHeader()->setMinimumSectionSize(83);
    pair->addWidget(m_seats,6); pair->addWidget(m_map,4);column->addLayout(pair,1);
    column->addWidget(theme::label("双击修改座位。席别填二等座、一等座或商务座，位置填靠窗、靠过道或中间座。点击车厢查看布局。","caption"));
    connect(generate,&QPushButton::clicked,this,[this]{
        Train t;
        auto status=readSeats(t);
        if (status.ok()) status=TrainAdminService::addCarriage(t,m_car->value(),m_rows->value(),SeatClass(m_type->currentIndex()));
        if (!status.ok()) {m_status->setText(status.message);return;}
        displaySeats(t.seats);
    });
    connect(drop,&QPushButton::clicked,this,[this]{
        if (m_seats->currentRow()>=0) m_seats->removeRow(m_seats->currentRow());
        renderSeats();
    });
    connect(remove,&QPushButton::clicked,this,[this]{
        QSignalBlocker block(m_seats);
        for (int i=m_seats->rowCount()-1;i>=0;--i)
            if (cell(m_seats,i,0).toInt()==m_car->value()) m_seats->removeRow(i);
        renderSeats();
    });
    connect(m_seats,&QTableWidget::itemChanged,this,&TrainEditorDialog::renderSeats);
    connect(m_map,&QTableWidget::cellClicked,this,[this](int r,int c){
        if (auto *item=m_map->item(r,c)) m_seats->selectRow(item->data(Qt::UserRole).toInt());
    });
    connect(m_formation,&PlanStrip::picked,m_car,&QSpinBox::setValue);
    connect(m_car,&QSpinBox::valueChanged,this,&TrainEditorDialog::renderSeats);
    if (!m_source.seats.isEmpty()) m_car->setValue(m_source.seats.first().carriageNumber);
    displaySeats(m_source.seats);
    return page;
}

void TrainEditorDialog::displaySeats(const QVector<Seat> &seats)
{
    QSignalBlocker block(m_seats);
    m_seats->setRowCount(int(seats.size()));
    int row=0;
    for (const auto &seat:seats) {
        QStringList fields={QString::number(seat.carriageNumber),QString::number(seat.rowNumber),seat.seatLabel,
                            ticket::type(seat.seatClass),ticket::position(seat.seatPosition),seat.seatID};
        for (int c=0;c<fields.size();++c) put(m_seats,row,c,fields[c]);
        ++row;
    }
    renderSeats();
}

ServiceResult TrainEditorDialog::readSeats(Train &t) const
{
    const QStringList classes={"二等座","一等座","商务座"},places={"靠窗","靠过道","中间座"};
    QSet<QString> seen;
    for (int row=0;row<m_seats->rowCount();++row) {
        auto id=cell(m_seats,row,5);
        auto type=classes.indexOf(cell(m_seats,row,3)),pos=places.indexOf(cell(m_seats,row,4));
        if (type<0 || pos<0 || id.isEmpty() || seen.contains(id))
            return {Code::InvalidData,QString("座位行 %1 席别、位置或编号无效，编号不能重复").arg(row+1)};
        seen.insert(id);
        t.seats.append({id,cell(m_seats,row,0).toInt(),cell(m_seats,row,1).toInt(),cell(m_seats,row,2),
                        SeatClass(type),SeatPosition(pos),{}});
    }
    return {Code::Success,{}};
}

// 按实际物理排号和列名排列座位。空缺位置保持空白，点击可定位到定义行。
void TrainEditorDialog::renderSeats()
{
    Train t;
    auto status=readSeats(t);
    m_map->clear();m_map->setRowCount(0);m_map->setColumnCount(0);
    m_formation->formation(t,m_car->value());
    if (!status.ok()) {m_capacity->setText(status.message);return;}
    QMap<int,int> rows;
    QMap<QString,int> columns;
    int count=0;
    for (const auto &s:t.seats) if (s.carriageNumber==m_car->value()) {
        rows.insert(s.rowNumber,0); columns.insert(s.seatLabel,0);++count;
    }
    m_capacity->setText(QString("全列定额  %1 席     /     %2 车   %3 席").arg(t.seats.size()).arg(m_car->value()).arg(count));
    int index=0;
    for (auto &r:rows) r=index++;
    index=0;
    for (auto &c:columns) c=index++;
    m_map->setRowCount(int(rows.size()));m_map->setColumnCount(int(columns.size()));
    m_map->setHorizontalHeaderLabels(columns.keys());
    QSet<QString> taken;
    for (const auto &s:m_source.seats) for (const auto &owner:s.occupiedByOrderID) if (!owner.isEmpty()) taken.insert(s.seatID);
    for (int i=0;i<t.seats.size();++i) {
        const auto &s=t.seats.at(i);
        if (s.carriageNumber!=m_car->value()) continue;
        auto row=rows.value(s.rowNumber),col=columns.value(s.seatLabel);
        if (m_map->item(row,col)) {m_capacity->setText("同车厢排与列重复，请修正");continue;}
        put(m_map,row,col,QString::number(s.rowNumber)+s.seatLabel+(taken.contains(s.seatID)?" 占":""));
        auto *item=m_map->item(row,col);
        item->setData(Qt::UserRole,i);
        item->setToolTip(s.seatID+" · "+ticket::position(s.seatPosition));
        item->setForeground(QColor(taken.contains(s.seatID)?tokens::warning:tokens::cyan));
    }
}
} // namespace rail::ui
