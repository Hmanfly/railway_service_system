// 首页品牌区，负责绘制装饰插画和发出系统信息请求。
#pragma once

#include <QWidget>
#include <QElapsedTimer>
#include <QTimer>
#include <QPixmap>

class QSvgRenderer;

namespace rail::ui {

class Banner final : public QWidget {
    Q_OBJECT

public:
    explicit Banner(QWidget *parent = nullptr, bool passenger = false);

    void setMotionEnabled(bool enabled);

signals:
    void informationRequested();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void updateMotion();
    void drawLights(QPainter &painter, double seconds);
    QSvgRenderer *m_illustration;
    QPixmap m_picture;
    QTimer m_frame;
    QElapsedTimer m_clock;
    qint64 m_elapsed = 0;
    bool m_enabled = false;
};

} // namespace rail::ui
