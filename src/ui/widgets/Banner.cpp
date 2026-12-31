// 按面板边界裁剪矢量背景，文字、按钮仍由布局管理器排列。
#include "ui/widgets/Banner.h"

#include "ui/Theme.h"

#include <QApplication>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSvgRenderer>
#include <QVBoxLayout>

namespace rail::ui {

Banner::Banner(QWidget *parent, bool passenger)
    : QWidget(parent), m_illustration(new QSvgRenderer(QString(":/images/express.svg"), this))
{
    setObjectName("banner");
    setMinimumHeight(226);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(tokens::gutter + tokens::medium, tokens::large,
                               tokens::gutter, tokens::large);
    layout->setSpacing(0);
    if (passenger) {
        m_frame.setInterval(33);
        connect(&m_frame,&QTimer::timeout,this,[this]{ update(); });
        connect(qApp,&QApplication::focusWindowChanged,this,[this]{ updateMotion(); });
        layout->addStretch();
        layout->addWidget(theme::label("AURORA RAIL","eyebrow"));
        layout->addSpacing(tokens::medium);
        layout->addWidget(theme::label("车票查询","display"));
        layout->addStretch();
        return;
    }
    auto *information = new QPushButton(theme::icon("info", tokens::background), "  系统信息");
    information->setObjectName("informationButton");
    information->setProperty("role", "primary");
    information->setIconSize(QSize(18, 18));
    information->setCursor(Qt::PointingHandCursor);
    layout->addStretch();
    layout->addWidget(theme::label("AURORA RAIL", "eyebrow"));
    layout->addSpacing(tokens::small);
    layout->addWidget(theme::label("智能高铁票务管理系统", "display"));
    layout->addSpacing(tokens::gutter);
    layout->addWidget(information, 0, Qt::AlignLeft);
    layout->addStretch();
    connect(information, &QPushButton::clicked, this, &Banner::informationRequested);
}

void Banner::setMotionEnabled(bool enabled)
{
    m_enabled = enabled;
    updateMotion();
    update();
}

void Banner::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    updateMotion();
}

void Banner::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    updateMotion();
}

void Banner::updateMotion()
{
    // 只在前台首页刷新。切页、打开模态窗口或失焦后冻结相位，恢复时光点不会跳跃。
    const bool running = m_enabled && isVisible() && window()->isActiveWindow() && !window()->isMinimized();
    if (running == m_frame.isActive()) return;
    if (running) {
        m_clock.start();
        m_frame.start();
    } else {
        m_elapsed += m_clock.elapsed();
        m_clock.invalidate();
        m_frame.stop();
    }
}

void Banner::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath contour;
    contour.addRoundedRect(bounds, tokens::radius, tokens::radius);
    painter.setClipPath(contour);
    // 静态矢量底图仅在窗口尺寸或屏幕像素比变化时重新光栅化。
    const qreal scale = devicePixelRatioF();
    if (m_picture.size()!=size()*scale || m_picture.devicePixelRatio()!=scale) {
        m_picture = QPixmap(size()*scale);
        m_picture.setDevicePixelRatio(scale);
        m_picture.fill(Qt::transparent);
        QPainter background(&m_picture);
        m_illustration->render(&background,bounds);
    }
    painter.drawPixmap(0,0,m_picture);
    if (m_enabled) {
        const auto ms = m_elapsed + (m_clock.isValid() ? m_clock.elapsed() : 0);
        drawLights(painter,ms/1000.0);
    }
    painter.setClipping(false);
    painter.setPen(QColor(tokens::outline));
    painter.drawPath(contour);
}

} // namespace rail::ui
