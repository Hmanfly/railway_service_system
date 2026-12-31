// 顶点独占正向乘车边链和反向前驱站链，后者仅用于可达性剪枝。
#pragma once
#include "models/TrainEdge.h"
#include "structures/SinglyLinkedList.h"

namespace rail {
struct StationNode {
    QString name;
    SinglyLinkedList<TrainEdge> outgoing;
    SinglyLinkedList<QString> predecessors;
};
} // namespace rail
