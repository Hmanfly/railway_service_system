// 独立的单线程节点分配检查。仅用于诊断，不链接进应用或 Qt Test。
#include "structures/LinkedQueue.h"
#include "structures/SinglyLinkedList.h"

#include <cstdio>
#include <cstdlib>
#include <new>
#include <utility>

namespace {

std::size_t allocations = 0;
std::size_t releases = 0;
constexpr int nodeCount = 100000;

} // namespace

// 此进程只测 int 节点。替换普通标量分配入口，避免测试框架的分配干扰计数。
void *operator new(std::size_t size)
{
    if (auto *memory = std::malloc(size ? size : 1)) {
        ++allocations;
        return memory;
    }
    throw std::bad_alloc();
}

void operator delete(void *memory) noexcept
{
    if (memory) {
        ++releases;
        std::free(memory);
    }
}

void operator delete(void *memory, std::size_t) noexcept
{
    ::operator delete(memory);
}

int main()
{
    const auto initialAllocations = allocations;
    const auto initialReleases = releases;
    {
        rail::SinglyLinkedList<int> list;
        for (int i = 0; i < nodeCount; ++i)
            list.pushFront(i % 13);
        list.mergeSort();
        if (allocations - initialAllocations != nodeCount || releases != initialReleases)
            return 1;

        list.removeIf([](int item) { return item % 3 == 1; });
        rail::SinglyLinkedList<int> target;
        target.pushBack(0);
        target = std::move(list);
        list.pushBack(0);
    }
    const auto listAllocations = allocations - initialAllocations;
    const auto listReleases = releases - initialReleases;

    {
        rail::LinkedQueue<int> queue;
        for (int i = 0; i < nodeCount; ++i)
            queue.enqueue(i);
        for (int i = 0; i < nodeCount / 4; ++i) {
            if (queue.dequeue() != i)
                return 2;
        }
        queue.removeByID(nodeCount - 1);
        queue.removeIf([](int item) { return item % 2 == 0; });
        queue.enqueue(1);
        auto target = std::move(queue);
        queue.enqueue(2);
    }
    const auto queueAllocations = allocations - initialAllocations - listAllocations;
    const auto queueReleases = releases - initialReleases - listReleases;
    std::printf("list new=%zu delete=%zu, queue new=%zu delete=%zu\n",
                listAllocations, listReleases, queueAllocations, queueReleases);

    // 两个作用域都额外插入了两个节点。退出作用域后，所有分配应已成对释放。
    const bool listBalanced = listAllocations == nodeCount + 2 && listAllocations == listReleases;
    const bool queueBalanced = queueAllocations == nodeCount + 2 && queueAllocations == queueReleases;
    return listBalanced && queueBalanced ? 0 : 3;
}
