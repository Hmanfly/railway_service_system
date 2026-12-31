// 单次成功凭证与多次历史共用相同快照组件，均无管理器和写权限。
#pragma once
#include "models/Order.h"
#include <QDialog>
namespace rail::ui {
QWidget *changeComparison(const ChangeRecord &record,const QStringList &names,const QVector<int> &remaining={});
class ChangeHistoryDialog final : public QDialog {
    Q_OBJECT
public:
    ChangeHistoryDialog(const Order &order,QWidget *parent=nullptr);
};
}
