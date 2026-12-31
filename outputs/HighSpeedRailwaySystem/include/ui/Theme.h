// 全局主题安装、图标着色与面板阴影，供全部 Widgets 复用。
#pragma once

#include "ui/DesignTokens.h"

#include <QIcon>
#include <QString>

class QApplication;
class QLabel;
class QWidget;

namespace rail::ui::theme {

// 在创建窗口前调用一次，初始化内嵌资源、字体及全局 QSS。
void install(QApplication &application);

// name 是资源中的图标名，color 为设计色值，size 为逻辑像素。
QIcon icon(const QString &name, const char *color = tokens::secondary, int size = 20);
QLabel *label(const QString &text, const char *role);
QLabel *badge(const QString &name, const char *color, int diameter);
// 短暂强调已发布的内容，动画关闭时不会安装图形效果。
void reveal(QWidget *target,bool enabled);
void addPanelShadow(QWidget *panel);

} // namespace rail::ui::theme
