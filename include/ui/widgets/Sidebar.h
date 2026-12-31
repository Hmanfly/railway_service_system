// 侧栏只管理入口的外观、可用状态和收展动效。
#pragma once

#include <QFrame>
#include <QList>

class QPushButton;
class QVariantAnimation;
class QVBoxLayout;

namespace rail::ui {

class Sidebar final : public QFrame {
    Q_OBJECT

public:
    explicit Sidebar(QWidget *parent = nullptr);
    void setCompact(bool compact, bool animate);
    void select(const QString &id);
    void setSearchAvailable(bool available);

signals:
    void settingsRequested();
    void searchRequested();
    void transferRequested();
    void ordersRequested();
    void waitRequested();
    void logsRequested();

private:
    void addCurrentPage(QVBoxLayout *layout);
    void addGroup(QVBoxLayout *layout, const QString &title, bool locked);
    QPushButton *addEntry(QVBoxLayout *layout, const QString &title,
                          const QString &iconName, bool enabled);
    void setCaptionsVisible(bool visible);

    QList<QWidget *> m_captions;
    QList<QPushButton *> m_entries;
    QVariantAnimation *m_transition;
    QPushButton *m_search;
    QPushButton *m_transfer;
    QPushButton *m_orders;
    QPushButton *m_wait;
    QPushButton *m_logs;
    bool m_compact = false;
};

} // namespace rail::ui
