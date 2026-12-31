// 真实停站与编组共享可滚动的计划视图，鼠标位置映射回站点或车厢。
#pragma once
#include "models/Train.h"
#include <QWidget>

namespace rail::ui {
class PlanStrip final:public QWidget {
    Q_OBJECT
public:
    explicit PlanStrip(bool animated=false);
    void route(const Train &t);
    void formation(const Train &t,int carriage);
signals:
    void picked(int key);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
private:
    struct Node {int key; QString title,sub,info; QColor color;};
    QVector<Node> m_nodes;
    bool m_cars=false;
    int m_selected=-1;
    double m_phase=0;
    int keyAt(int x) const;
    void fit();
};
}
