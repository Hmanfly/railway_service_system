// 自动方案由服务试算。选中顺序对应乘客顺序，切换车次只切换局部选择，不复制其他车次的座位号。
#include "ui/widgets/JourneySeatPicker.h"
#include "infrastructure/ApplicationController.h"
#include "ui/Theme.h"
#include "../dialogs/TicketText.h"
#include <QComboBox>
#include <QButtonGroup>
#include <QCheckBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QMap>

namespace rail::ui {
JourneySeatPicker::JourneySeatPicker(ApplicationController &app,const BookingRequest &request,const QString &changeID)
    : m_app(app),m_changeID(changeID), m_count(request.passengerCount), m_leg(new QComboBox), m_carriage(new QComboBox),
      m_position(new QComboBox), m_preferred(new QComboBox), m_relax(new QCheckBox("允许放宽偏好")),
      m_note(theme::label({},"secondary")), m_map(new QScrollArea)
{
    auto *root=new QVBoxLayout(this);
    root->setContentsMargins(0,0,0,0);
    auto *body=new QHBoxLayout;
    auto *options=new QVBoxLayout;
    auto *panel=new QWidget;
    panel->setLayout(options);
    auto *side=new QScrollArea;
    side->setFrameShape(QFrame::NoFrame);
    side->setWidgetResizable(true);
    side->setWidget(panel);
    side->setFixedWidth(277);
    body->addWidget(side);
    auto *segments=new QButtonGroup(this);
    for (const auto &leg:request.legs) {
        Choice c;
        c.leg=leg;
        c.manual=!leg.selectedSeatIDs.isEmpty();
        m_choices.append(c);
        const int i=int(m_choices.size())-1;
        const auto info=app.bookings().describe({leg.runID,leg.fromIndex,leg.toIndex,{},0,leg.preference.seatClass});
        m_leg->addItem(QString("%1   %2   %3 → %4").arg(i+1).arg(info.number,info.from.stationName,info.to.stationName));
        auto *button=new QPushButton(QString("第 %1 段 · 待分配").arg(i+1));
        button->setObjectName(QString("legState%1").arg(i));
        button->setProperty("role","segment");
        button->setCheckable(true);
        button->setAutoDefault(false);
        segments->addButton(button,i);
        connect(button,&QPushButton::toggled,this,[this,i](bool selected) {
            if (selected) m_leg->setCurrentIndex(i);
        });
        options->addWidget(button);
        m_segments.append(button);
    }
    options->addStretch();
    auto *right=new QVBoxLayout;
    controls(right);
    m_map->setObjectName("seatPlane");
    m_map->setWidgetResizable(true);
    m_map->setFrameShape(QFrame::NoFrame);
    right->addWidget(m_map,1);
    m_note->setObjectName("selectionNote");
    m_note->setWordWrap(true);
    right->addWidget(m_note);
    body->addLayout(right,1);
    root->addLayout(body);
    connect(m_leg,&QComboBox::currentIndexChanged,this,&JourneySeatPicker::selectLeg);
}

void JourneySeatPicker::controls(QVBoxLayout *layout)
{
    auto *top=new QHBoxLayout;
    m_leg->setObjectName("journeyLeg");
    m_leg->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_carriage->setObjectName("showCarriage");
    top->addWidget(m_leg,1);
    top->addWidget(theme::label("查看车厢","caption"));
    top->addWidget(m_carriage);
    auto *autoSeat=new QPushButton("重新自动分配");
    autoSeat->setObjectName("autoSeats");
    autoSeat->setProperty("role","outline");
    top->addWidget(autoSeat);
    layout->addLayout(top);
    auto *preferences=new QHBoxLayout;
    m_position->setObjectName("journeyPosition");
    m_position->addItems({"不限位置","靠窗","靠过道","中间座"});
    m_preferred->setObjectName("journeyCarriage");
    preferences->addWidget(m_position);
    preferences->addWidget(m_preferred);
    preferences->addWidget(m_relax);
    auto *all=new QPushButton("偏好应用全程");
    all->setObjectName("allPreferences");
    preferences->addWidget(all);
    layout->addLayout(preferences);
    auto *legend=theme::label("按乘客顺序点选    ·    空闲可选    /    已占不可选    /    青色为候选座位，尚未锁座","caption");
    legend->setWordWrap(true);
    layout->addWidget(legend);
    connect(m_carriage,&QComboBox::currentIndexChanged,this,&JourneySeatPicker::render);
    connect(autoSeat,&QPushButton::clicked,this,[this] {
        auto &c=m_choices[m_index];
        c.manual=false;
        c.leg.selectedSeatIDs.clear();
        plan(m_index);
        render();
    });
    connect(m_position,&QComboBox::currentIndexChanged,this,&JourneySeatPicker::readPreference);
    connect(m_preferred,&QComboBox::currentIndexChanged,this,&JourneySeatPicker::readPreference);
    connect(m_relax,&QCheckBox::toggled,this,&JourneySeatPicker::readPreference);
    connect(all,&QPushButton::clicked,this,[this] {
        const auto &p=m_choices.at(m_index).leg.preference;
        for (int i=0;i<m_choices.size();++i) {
            auto &leg=m_choices[i].leg;
            const auto type=leg.preference.seatClass;
            leg.preference=p;
            leg.preference.seatClass=type;
            plan(i); // 保留已有手选，若与新偏好冲突则要求用户处理。
        }
        render();
    });
}

void JourneySeatPicker::readPreference()
{
    auto &p=m_choices[m_index].leg.preference;
    p.seatPosition.reset();
    p.preferredCarriage.reset();
    if (m_position->currentIndex()>0) p.seatPosition=SeatPosition(m_position->currentIndex()-1);
    if (m_preferred->currentIndex()>0) p.preferredCarriage=m_preferred->currentData().toInt();
    p.allowFallback=m_relax->isChecked();
    plan(m_index);
    render();
}

void JourneySeatPicker::refresh()
{
    for (int i=0;i<m_choices.size();++i) plan(i);
    selectLeg(m_index);
}

void JourneySeatPicker::plan(int index)
{
    auto &c=m_choices[index];
    const auto &leg=c.leg;
    c.view={};
    SeatAllocationPlan plan;
    auto result=m_changeID.isEmpty()
        ?m_app.inventory(leg.runID,leg.fromIndex,leg.toIndex,leg.preference.seatClass,c.view)
        :m_app.changes().seatView(m_changeID,leg,c.view,plan);
    if (m_changeID.isEmpty() && result.ok()) result=m_app.bookings().previewSeats(leg,m_count,plan);
    c.valid=result.ok() && (!c.manual || leg.selectedSeatIDs.size()==m_count);
    c.suggestion=c.manual ? leg.selectedSeatIDs : plan.selectedSeatIDs;
    c.note=c.valid ? plan.explanation : result.message;
    auto *button=m_segments.at(index);
    const QString state=c.valid ? "分配成功 · 待确认" : c.manual && c.suggestion.size()<m_count ? "待分配" : "分配失败";
    button->setText(QString("第 %1 段    %2    %3\n%4    %5 / %6 席")
        .arg(index+1).arg(c.view.trainNumber,ticket::type(leg.preference.seatClass),state)
        .arg(c.suggestion.size()).arg(m_count));
}

void JourneySeatPicker::selectLeg(int index)
{
    if (index<0 || index>=m_choices.size()) return;
    m_index=index;
    for (int i=0;i<m_segments.size();++i) m_segments[i]->setChecked(i==index);
    const auto &c=m_choices.at(index);
    const auto &p=c.leg.preference;
    const QSignalBlocker a(m_carriage), b(m_position), d(m_preferred), e(m_relax);
    m_carriage->clear();
    m_preferred->clear();
    m_preferred->addItem("不限车厢",0);
    int focus=-1;
    for (const auto &row:c.view.rows) {
        const int n=row.carriageNumber;
        if (m_carriage->findData(n)<0) {
            m_carriage->addItem(QString("%1 车").arg(n),n);
            m_preferred->addItem(QString("优先 %1 车").arg(n),n);
        }
        if (row.seatID==c.suggestion.value(0)) focus=n;
    }
    if (focus>0) m_carriage->setCurrentIndex(m_carriage->findData(focus));
    m_position->setCurrentIndex(p.seatPosition?int(*p.seatPosition)+1:0);
    if (p.preferredCarriage && m_preferred->findData(*p.preferredCarriage)<0)
        m_preferred->addItem(QString("%1 车（无）").arg(*p.preferredCarriage),*p.preferredCarriage);
    m_preferred->setCurrentIndex(m_preferred->findData(p.preferredCarriage.value_or(0)));
    m_relax->setChecked(p.allowFallback);
    render();
}

// 仅以物理排号、座位标签和车厢定位。未知布局按原标签排列，不从 seatID 猜测邻座关系。
void JourneySeatPicker::render()
{
    const auto &c=m_choices.at(m_index);
    QMap<int,QMap<QString,SeatInventoryRow>> rows;
    QMap<QString,int> columns;
    for (const auto &row:c.view.rows) {
        if (row.carriageNumber!=m_carriage->currentData().toInt()) continue;
        rows[row.rowNumber].insert(row.seatLabel,row);
        columns.insert(row.seatLabel,0);
    }
    int col=1;
    for (auto it=columns.begin();it!=columns.end();++it) {
        if (it.key()=="D") ++col;
        it.value()=col++;
    }
    auto *page=new QWidget;
    auto *grid=new QGridLayout(page);
    grid->setAlignment(Qt::AlignHCenter|Qt::AlignTop);
    grid->setSpacing(10);
    int line=0;
    for (auto it=rows.cbegin();it!=rows.cend();++it,++line) {
        grid->addWidget(theme::label(QString("%1 排").arg(it.key()),"caption"),line,0);
        for (const auto &row:it.value()) {
            auto *button=new QPushButton;
            button->setObjectName("seat_"+row.seatID);
            button->setProperty("role","seat");
            button->setAutoDefault(false);
            const int selected=int(c.suggestion.indexOf(row.seatID));
            const bool full=c.manual && selected<0 && c.suggestion.size()>=m_count;
            const auto state=!row.available?QString("已占"):selected>=0?QString("乘客 %1").arg(selected+1)
                :full?QString("不可选"):QString("空闲");
            button->setText(row.seatLabel+"  "+ticket::position(row.position)+"\n"+state);
            button->setToolTip(QString("%1 车 · ").arg(row.carriageNumber)+row.seatID);
            button->setCheckable(true);
            button->setChecked(selected>=0);
            button->setEnabled(row.available && !full);
            connect(button,&QPushButton::toggled,this,[this,id=row.seatID]{ toggle(id); });
            grid->addWidget(button,line,columns.value(row.seatLabel));
        }
    }
    if (columns.contains("D")) grid->setColumnMinimumWidth(columns.value("D")-1,25);
    if (auto *old=m_map->takeWidget()) old->deleteLater();
    m_map->setWidget(page);
    m_note->setText((c.manual?"手选  ":"自动  ")+c.suggestion.join("  /  ")+"    ·    "+
        (c.manual && c.suggestion.size()<m_count ? QString("请选满 %1 个座位").arg(m_count) : c.note));
}

void JourneySeatPicker::toggle(const QString &id)
{
    auto &c=m_choices[m_index];
    c.manual=true;
    auto &ids=c.leg.selectedSeatIDs;
    if (!ids.removeOne(id) && ids.size()<m_count) ids.append(id);
    plan(m_index);
    render();
    theme::reveal(m_map->widget()->findChild<QPushButton *>("seat_"+id),m_app.settings().animationEnabled);
}

ServiceResult JourneySeatPicker::apply(BookingRequest &request) const
{
    for (int i=0;i<m_choices.size();++i) {
        const auto &c=m_choices.at(i);
        if (!c.valid) return {ServiceResult::Code::InvalidQuery,QString("第 %1 段尚未分配完成，请重新选座或调整偏好").arg(i+1)};
    }
    for (int i=0;i<m_choices.size();++i) request.legs[i]=m_choices.at(i).leg;
    return {ServiceResult::Code::Success,{}};
}
} // namespace rail::ui
