// 换乘查询窗口收集条件和展示路线，交易由独立窗口发起。由控制器统一检查库存状态。
#pragma once
#include "services/TrainSearchTypes.h"
#include "services/TransferSearchTypes.h"
#include <QDialog>

class QComboBox;
class QCheckBox;
class QPushButton;
class QDateEdit;
class QTimeEdit;
class QSpinBox;
class QLabel;
class QScrollArea;
class QHBoxLayout;
class QVBoxLayout;

namespace rail { class ApplicationController; }

namespace rail::ui {
class TransferSearchDialog final : public QDialog {
    Q_OBJECT
    bool m_passenger = false;
public:
    void showPassengerResults();
    explicit TransferSearchDialog(const ApplicationController &controller, QWidget *parent = nullptr,
                                  std::optional<TrainSearchQuery> initial = {});
    explicit TransferSearchDialog(ApplicationController &controller, QWidget *parent = nullptr,
                                  std::optional<TrainSearchQuery> initial = {});
    void selectForChange(ApplicationController &app,const QString &orderID);
    std::optional<TransferRoute> choice() const { return m_choice; }
    ~TransferSearchDialog() override;
    void setSearchBudget(const SearchBudget &budget) { stopSearch(); m_budget = budget; m_budget.cancelled.reset(); }
private:
    qint64 m_displayRevision=-1;
    void render();
    void resizeEvent(QResizeEvent *event) override;
    QPushButton *m_detailButton = nullptr;
    void actions(QVBoxLayout *layout);
    void compare();
    ApplicationController *m_changeApp=nullptr;
    QString m_changeID;
    std::optional<TransferRoute> m_choice;
    ApplicationController *m_writer=nullptr;
    QPushButton *m_book=nullptr, *m_queue=nullptr, *m_compare=nullptr;
    void stopSearch();
    void inputs(QVBoxLayout *layout, const TrainSearchQuery &initial);
    void resultPanel(QVBoxLayout *layout);
    TransferSearchQuery query() const;
    void search();
    void clearResults(const QString &message);
    void showRoute(int index);
    void showCards();

    const ApplicationController &m_controller;
    QComboBox *m_from;
    QComboBox *m_to;
    QDateEdit *m_date;
    QTimeEdit *m_time;
    QComboBox *m_class;
    QSpinBox *m_count;
    QSpinBox *m_transfers;
    QSpinBox *m_wait;
    QComboBox *m_sort;
    QLabel *m_summary;
    QLabel *m_empty;
    QWidget *m_results;
    QScrollArea *m_cards;
    QScrollArea *m_timeline;
    QLabel *m_title;
    QLabel *m_fare;
    TransferSearchResults m_data;
    SearchBudget m_budget;
    QCheckBox *m_inclusive;
    QPushButton *m_cancel;
    int m_selected = -1;
};
} // namespace rail::ui
