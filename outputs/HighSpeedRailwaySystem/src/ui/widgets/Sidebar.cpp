// 导航按钮共享紧凑模式、焦点和当前页样式。
#include "ui/widgets/Sidebar.h"

#include "ui/Theme.h"

#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVariantAnimation>
#include <QVBoxLayout>

namespace rail::ui {

Sidebar::Sidebar(QWidget *parent)
    : QFrame(parent), m_transition(new QVariantAnimation(this))
{
    setObjectName("sidebar");
    setFixedWidth(tokens::sidebarWidth);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(tokens::gap, tokens::gap, tokens::gap, tokens::gap);
    layout->setSpacing(tokens::unit);

    auto *brand = new QHBoxLayout;
    brand->setSpacing(tokens::small);
    auto *mark = new QLabel;
    mark->setFixedSize(44, 44);
    mark->setAlignment(Qt::AlignCenter);
    mark->setPixmap(theme::icon("brand", tokens::cyan, 39).pixmap(39, 39));
    auto *name = theme::label("Aurora Rail", "brand");
    m_captions.append(name);
    brand->addWidget(mark);
    brand->addWidget(name, 1);
    layout->addLayout(brand);
    layout->addSpacing(tokens::medium);

    addCurrentPage(layout);
    addGroup(layout, "票务服务", false);
    m_search = addEntry(layout, "直达查询", "search", false);
    connect(m_search, &QPushButton::clicked, this, &Sidebar::searchRequested);
    m_transfer = addEntry(layout, "中转换乘", "transfer", false);
    connect(m_transfer, &QPushButton::clicked, this, &Sidebar::transferRequested);
    m_orders = addEntry(layout, "我的订单", "orders", false);
    connect(m_orders, &QPushButton::clicked, this, &Sidebar::ordersRequested);
    m_wait = addEntry(layout, "候补管理", "wait", false);
    connect(m_wait, &QPushButton::clicked, this, &Sidebar::waitRequested);
    addEntry(layout, "班次与选座", "seat", false);
    addGroup(layout, "运营管理", false);
    addEntry(layout, "票务统计", "chart", false);
    addEntry(layout, "车次管理", "train", false);
    m_logs = addEntry(layout, "操作日志", "log", false);
    connect(m_logs, &QPushButton::clicked, this, &Sidebar::logsRequested);
    layout->addStretch();
    auto *line = new QFrame;
    line->setProperty("role", "line");
    line->setFixedHeight(1);
    layout->addWidget(line);
    layout->addSpacing(tokens::small);
    auto *settings = addEntry(layout, "系统设置", "settings", true);
    settings->setCursor(Qt::PointingHandCursor);
    connect(settings, &QPushButton::clicked, this, &Sidebar::settingsRequested);
    setCaptionsVisible(true);

    m_transition->setDuration(tokens::transitionMs);
    m_transition->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_transition, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { setFixedWidth(value.toInt()); });
    connect(m_transition, &QVariantAnimation::finished, this,
            [this] { setCaptionsVisible(!m_compact); });
}

void Sidebar::addCurrentPage(QVBoxLayout *layout)
{
    auto *home = addEntry(layout, "系统首页", "home", false);
    home->setToolTip("系统首页");
    home->setProperty("active", true);
}

void Sidebar::select(const QString &id)
{
    for (auto *entry : m_entries) {
        entry->setProperty("active", entry->objectName() == id + "Entry");
        entry->style()->unpolish(entry);
        entry->style()->polish(entry);
    }
}

void Sidebar::setSearchAvailable(bool available)
{
    for (auto *entry : {m_wait, m_logs, m_transfer}) {
        entry->setEnabled(available);
        entry->setCursor(available ? Qt::PointingHandCursor : Qt::ArrowCursor);
        entry->setToolTip(available ? entry->accessibleName() : "请先加载有效票务数据");
    }
    m_orders->setEnabled(available);
    m_orders->setCursor(available ? Qt::PointingHandCursor : Qt::ArrowCursor);
    m_orders->setToolTip(available ? "按订单号或手机号查询订单" : "请先加载有效车次和订单");
    m_search->setEnabled(available);
    m_search->setCursor(available ? Qt::PointingHandCursor : Qt::ArrowCursor);
    m_search->setToolTip(available ? "查询直达车次与票价" : "请先在系统信息中加载有效车次");
}

void Sidebar::addGroup(QVBoxLayout *layout, const QString &title, bool locked)
{
    auto *container = new QWidget;
    container->setFixedHeight(42);
    auto *heading = new QHBoxLayout(container);
    heading->setContentsMargins(tokens::gap, tokens::medium, tokens::gap, 0);
    auto *label = theme::label(title, "group");
    heading->addWidget(label);
    heading->addStretch();
    m_captions.append(label);
    if (locked) {
        auto *lock = new QLabel;
        lock->setPixmap(theme::icon("lock", tokens::muted, 14).pixmap(14, 14));
        container->setToolTip(title + "尚未开放");
        heading->addWidget(lock);
        m_captions.append(lock);
    }
    layout->addWidget(container);
}

QPushButton *Sidebar::addEntry(QVBoxLayout *layout, const QString &title,
                               const QString &iconName, bool enabled)
{
    auto *entry = new QPushButton(theme::icon(iconName), title);
    entry->setObjectName(iconName + "Entry");
    entry->setAccessibleName(title);
    entry->setToolTip(enabled ? title : title + "尚未开放");
    entry->setEnabled(enabled);
    entry->setIconSize(QSize(20, 20));
    entry->setFixedHeight(44);
    m_entries.append(entry);
    layout->addWidget(entry);
    return entry;
}

void Sidebar::setCaptionsVisible(bool visible)
{
    for (auto *caption : m_captions)
        caption->setVisible(visible);
    for (auto *entry : m_entries) {
        entry->setText(visible ? "   " + entry->accessibleName() : QString());
        entry->setProperty("role", visible ? "navigation" : "compact");
        entry->style()->unpolish(entry);
        entry->style()->polish(entry);
    }
}

void Sidebar::setCompact(bool compact, bool animate)
{
    // 快速反向点击时以当前宽度作为起点，收拢期间预先隐藏标题，避免文字被裁切。
    m_compact = compact;
    m_transition->stop();
    const int target = compact ? tokens::compactWidth : tokens::sidebarWidth;
    if (!animate || width() == target) {
        setFixedWidth(target);
        setCaptionsVisible(!compact);
        return;
    }
    setCaptionsVisible(false);
    m_transition->setStartValue(width());
    m_transition->setEndValue(target);
    m_transition->start();
}

} // namespace rail::ui
