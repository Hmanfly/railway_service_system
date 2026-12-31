// 把设计常量注入共享样式表，集中处理跨平台字体和高分屏图标。
#include "ui/Theme.h"

#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QGraphicsDropShadowEffect>
#include <QLabel>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QMap>
#include <QPainter>
#include <QSvgRenderer>
#include <QWidget>

// 静态库中的资源需显式注册，避免链接器丢弃未直接引用的资源对象。
static void registerThemeResources()
{
    Q_INIT_RESOURCE(resources);
}

namespace rail::ui::theme {
namespace {

QByteArray readResource(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Cannot open embedded resource %s", qPrintable(path));
    return file.readAll();
}

QString styleSheet()
{
    QString sheet = QString::fromUtf8(readResource(":/styles/aurora.qss"));
    const QMap<QString, QString> values{
        {"background", tokens::background}, {"sidebar", tokens::sidebar},
        {"panel", tokens::panel}, {"hovered", tokens::hovered},
        {"cyan", tokens::cyan}, {"blue", tokens::blue},
        {"warning", tokens::warning}, {"error", tokens::error}, {"success", tokens::success}, {"text", tokens::text},
        {"secondary", tokens::secondary}, {"muted", tokens::muted},
        {"outline", tokens::outline}, {"selected", tokens::selected},
        {"radius", QString::number(tokens::radius)},
        {"controlRadius", QString::number(tokens::controlRadius)},
        {"caption", QString::number(tokens::caption)}, {"body", QString::number(tokens::body)},
        {"heading", QString::number(tokens::heading)}, {"display", QString::number(tokens::display)},
        {"small", QString::number(tokens::small)}, {"medium", QString::number(tokens::medium)},
        {"gap", QString::number(tokens::gap)}
    };
    for (auto entry = values.cbegin(); entry != values.cend(); ++entry)
        sheet.replace("{" + entry.key() + "}", entry.value());
    return sheet;
}

} // namespace

void install(QApplication &application)
{
    registerThemeResources();
    application.setStyle("Fusion");
    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    const auto families = QFontDatabase::families();
    for (const QString family : {"PingFang SC", "Microsoft YaHei UI", "Noto Sans CJK SC"}) {
        if (families.contains(family)) {
            font.setFamily(family);
            break;
        }
    }
    font.setPixelSize(tokens::body);
    application.setFont(font);
    application.setStyleSheet(styleSheet());
}

QIcon icon(const QString &name, const char *color, int size)
{
    auto svg = readResource(":/icons/" + name + ".svg");
    svg.replace("currentColor", color);
    QSvgRenderer renderer(svg);
    QPixmap pixels(size * 2, size * 2);
    pixels.setDevicePixelRatio(2.0);
    pixels.fill(Qt::transparent);
    QPainter painter(&pixels);
    renderer.render(&painter, QRectF(0, 0, size, size));
    painter.end();

    QIcon result(pixels);
    // 覆盖平台默认的禁用灰度滤镜，保持深色主题上的线条对比度。
    result.addPixmap(pixels, QIcon::Disabled);
    return result;
}

QLabel *label(const QString &text, const char *role)
{
    auto *widget = new QLabel(text);
    widget->setTextFormat(Qt::PlainText);
    widget->setProperty("role", role);
    return widget;
}

QLabel *badge(const QString &name, const char *color, int diameter)
{
    QPixmap image(diameter * 2, diameter * 2);
    image.setDevicePixelRatio(2.0);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QColor tint(color);
    tint.setAlpha(32);
    painter.setBrush(tint);
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(QRect(0, 0, diameter, diameter), tokens::controlRadius,
                            tokens::controlRadius);
    const int iconSize = diameter / 2;
    const int inset = (diameter - iconSize) / 2;
    icon(name, color, iconSize).paint(&painter, inset, inset, iconSize, iconSize);
    painter.end();

    auto *widget = new QLabel;
    widget->setPixmap(image);
    return widget;
}

void reveal(QWidget *target,bool enabled)
{
    if (!target || !enabled || target->graphicsEffect()) return;
    auto *effect=new QGraphicsOpacityEffect(target);
    target->setGraphicsEffect(effect);
    auto *fade=new QPropertyAnimation(effect,"opacity",effect);
    fade->setObjectName("reveal");
    fade->setDuration(tokens::transitionMs);
    fade->setStartValue(0.48);
    fade->setEndValue(1.);
    fade->setEasingCurve(QEasingCurve::OutCubic);
    // 切换过快时由控件所有权清理。结束后移除效果，避免持续分配离屏缓冲。
    QObject::connect(fade,&QPropertyAnimation::finished,target,[target,effect]{
        if (target->graphicsEffect()==effect) target->setGraphicsEffect(nullptr);
    },Qt::QueuedConnection);
    fade->start();
}

void addPanelShadow(QWidget *panel)
{
    auto *effect = new QGraphicsDropShadowEffect(panel);
    effect->setBlurRadius(tokens::shadowBlur);
    effect->setOffset(0, tokens::shadowOffset);
    effect->setColor(QColor(tokens::shadow));
    panel->setGraphicsEffect(effect);
}

} // namespace rail::ui::theme
