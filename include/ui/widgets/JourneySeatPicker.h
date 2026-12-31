// 按运行实例显示每一段的物理座位。只编辑请求副本，不执行库存提交。
#pragma once
#include "models/SeatInventoryView.h"
#include "services/BookingService.h"
#include <QWidget>

class QComboBox;
class QCheckBox;
class QScrollArea;
class QLabel;
class QPushButton;
class QVBoxLayout;
namespace rail { class ApplicationController; }

namespace rail::ui {
class JourneySeatPicker final : public QWidget {
    Q_OBJECT
public:
    JourneySeatPicker(ApplicationController &app, const BookingRequest &request,const QString &changeID={});
    // 同步预览后仍不持有座位。只有整笔订单成交才会占用。
    void refresh();
    ServiceResult apply(BookingRequest &request) const;
private:
    struct Choice {
        BookingLeg leg;
        SeatInventoryView view;
        QStringList suggestion;
        QString note;
        bool manual = false;
        bool valid = false;
    };
    void controls(QVBoxLayout *layout);
    void selectLeg(int index);
    void plan(int index);
    void render();
    void toggle(const QString &seatID);
    void readPreference();
    ApplicationController &m_app;
    QString m_changeID;
    int m_count;
    int m_index = 0;
    QVector<Choice> m_choices;
    QComboBox *m_leg, *m_carriage, *m_position, *m_preferred;
    QCheckBox *m_relax;
    QLabel *m_note;
    QScrollArea *m_map;
    QVector<QPushButton *> m_segments;
};
} // namespace rail::ui
