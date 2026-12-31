// 在列车插画原始坐标系内绘制光效。位置只由经过的时间决定，与帧率和业务时钟无关。
#include "ui/widgets/Banner.h"
#include "ui/DesignTokens.h"

#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace rail::ui {
namespace {
QColor tint(const char *color, int alpha)
{
    QColor result(color);
    result.setAlpha(alpha);
    return result;
}

// 光带的首尾淡出，循环时整条尾迹已越过边界。三条轨道使用不同速度营造纵深。
void railLight(QPainter &painter, QLineF rail, double phase, const char *color)
{
    const double t = std::fmod(phase,1.0)*1.55-0.22;
    const auto head = rail.pointAt(t);
    const auto tail = rail.pointAt(t-0.32);
    QLinearGradient light(tail,head);
    light.setColorAt(0,Qt::transparent);
    light.setColorAt(0.68,tint(color,190));
    light.setColorAt(0.9,tint(tokens::text,235));
    light.setColorAt(1,Qt::transparent);
    painter.setPen(QPen(light,3.2,Qt::SolidLine,Qt::RoundCap));
    painter.drawLine(tail,head);
    painter.setOpacity(0.18);
    painter.setPen(QPen(light,10,Qt::SolidLine,Qt::RoundCap));
    painter.drawLine(tail,head);
    painter.setOpacity(1);
}

void sky(QPainter &painter, double seconds)
{
    const auto wave = 13*std::sin(seconds*0.85);
    QPainterPath curtain;
    curtain.moveTo(404,107);
    curtain.cubicTo(621,101,658,8+wave,800,40+wave);
    curtain.cubicTo(940,72+wave,1010,94-wave,1250,-24);
    curtain.lineTo(1250,-70);
    curtain.lineTo(404,-70);
    curtain.closeSubpath();
    QLinearGradient color(385,0,1220,0);
    color.setColorAt(0,Qt::transparent);
    color.setColorAt(0.38+wave/170,tint(tokens::cyan,75));
    color.setColorAt(0.66+wave/190,tint(tokens::violet,90));
    color.setColorAt(1,Qt::transparent);
    painter.fillPath(curtain,color);
    painter.setPen(Qt::NoPen);
    constexpr QPointF stars[]={{448,58},{489,58},{593,80},{647,77},{703,40},
                                {751,18},{891,54},{929,46},{1037,26},{1102,59},{1177,53}};
    int index = 0;
    for (const auto &star : stars) {
        const double intensity = 0.5+0.5*std::sin(1.9*seconds+2.4*index++);
        QRadialGradient halo(star,2+intensity*4);
        halo.setColorAt(0,tint(tokens::text,int(220*intensity)));
        halo.setColorAt(1,Qt::transparent);
        painter.setBrush(halo);
        painter.drawEllipse(star,6,6);
    }
}
}

void Banner::drawLights(QPainter &painter, double seconds)
{
    painter.save();
    painter.scale(width()/1200.0,height()/340.0);
    painter.setCompositionMode(QPainter::CompositionMode_Screen);
    sky(painter,seconds);
    painter.save();
    painter.translate(596,224);
    painter.rotate(-9);
    painter.scale(1,0.25);
    QRadialGradient lamp(0,0,110+20*std::sin(2.2*seconds));
    lamp.setColorAt(0,tint(tokens::cyan,165));
    lamp.setColorAt(1,Qt::transparent);
    painter.setBrush(lamp);
    painter.drawEllipse(QPointF(0,0),135,135);
    painter.restore();
    railLight(painter,{295,340,1200,182},seconds/2.6+0.18,tokens::cyan);
    railLight(painter,{632,340,1200,199},seconds/1.7+0.46,tokens::cyan);
    railLight(painter,{890,340,1200,229},seconds/1.25+0.72,tokens::violet);
    painter.restore();
}
}
