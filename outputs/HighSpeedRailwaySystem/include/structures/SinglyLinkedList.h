// 通用单链表。节点由前驱独占，尾指针只观察末节点，不参与释放。
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <utility>

namespace rail {

template<typename T>
class SinglyLinkedList {
    struct Node {
        explicit Node(T &&item) : value(std::move(item)) {}

        T value;
        std::unique_ptr<Node> next;
    };

public:
    SinglyLinkedList() = default;
    ~SinglyLinkedList() { clear(); }

    // 禁止复制整条链。移动后源对象恢复为空，可继续使用。
    SinglyLinkedList(const SinglyLinkedList &) = delete;
    SinglyLinkedList &operator=(const SinglyLinkedList &) = delete;

    SinglyLinkedList(SinglyLinkedList &&other) noexcept { appendChain(other); }

    SinglyLinkedList &operator=(SinglyLinkedList &&other) noexcept
    {
        if (this != &other) {
            clear();
            appendChain(other);
        }
        return *this;
    }

    [[nodiscard]] bool empty() const noexcept { return m_size == 0; }
    [[nodiscard]] std::size_t size() const noexcept { return m_size; }

    void pushFront(T value)
    {
        auto node = std::make_unique<Node>(std::move(value));
        if (empty())
            m_tail = node.get();
        node->next = std::move(m_head);
        m_head = std::move(node);
        ++m_size;
    }

    void pushBack(T value)
    {
        auto node = std::make_unique<Node>(std::move(value));
        // 尾节点的 next 或空链的头指针接管新节点，无需遍历。
        auto &link = m_tail ? m_tail->next : m_head;
        link = std::move(node);
        m_tail = link.get();
        ++m_size;
    }

    // 返回首个满足谓词的元素，找不到返回 nullptr。借用期止于该节点被删除。
    template<typename Predicate>
    [[nodiscard]] T *find(Predicate matches)
    {
        for (Node *node = m_head.get(); node; node = node->next.get()) {
            if (matches(std::as_const(node->value)))
                return std::addressof(node->value);
        }
        return nullptr;
    }

    template<typename Predicate>
    [[nodiscard]] const T *find(Predicate matches) const
    {
        for (const Node *node = m_head.get(); node; node = node->next.get()) {
            if (matches(node->value))
                return std::addressof(node->value);
        }
        return nullptr;
    }

    // 按值只删首次出现的元素。即使 value 引用该元素，删除后也不再读取它。
    bool remove(const T &value)
    {
        return eraseMatching([&](const T &item) { return item == value; }, true) != 0;
    }

    // 删除全部命中项并返回数量，保留其他元素的相对顺序。
    template<typename Predicate>
    std::size_t removeIf(Predicate matches)
    {
        return eraseMatching(matches, false);
    }

    // 回调可修改元素值。遍历、比较或筛选期间不得从回调改变链表结构。
    template<typename Visitor>
    void forEach(Visitor visit)
    {
        for (Node *node = m_head.get(); node; node = node->next.get())
            visit(node->value);
    }

    template<typename Visitor>
    void forEach(Visitor visit) const
    {
        for (const Node *node = m_head.get(); node; node = node->next.get())
            visit(node->value);
    }

    void clear() noexcept
    {
        // 逐个断开 next，让每次析构只释放一个节点，长链也只需常量栈空间。
        while (m_head)
            takeHead();
    }

    // 按严格弱序原地稳定排序。每层拆分与合并共 O(n)，二分产生 O(log n) 层，
    // 总时间 O(n log n)，递归栈 O(log n)。不新建数据节点，不搬动元素值。
    template<typename Compare = std::less<>>
    void mergeSort(Compare before = {})
    {
        sortChain(before);
    }

private:
    // 前提为非空。返回已脱离链表的单个节点，供释放或重新连接。
    std::unique_ptr<Node> takeHead() noexcept
    {
        auto node = std::move(m_head);
        m_head = std::move(node->next);
        --m_size;
        if (!m_head)
            m_tail = nullptr;
        return node;
    }

    template<typename Predicate>
    std::size_t eraseMatching(Predicate &&matches, bool firstOnly)
    {
        const auto originalSize = m_size;
        Node *previous = nullptr;
        auto *link = &m_head;
        while (*link) {
            if (!matches(std::as_const((*link)->value))) {
                previous = link->get();
                link = &previous->next;
                continue;
            }
            // link 指向拥有当前节点的指针。接回后继时不前进，可连续删除相邻节点。
            auto removed = std::move(*link);
            *link = std::move(removed->next);
            --m_size;
            if (!*link)
                m_tail = previous; // 删尾时回退一步，删至空链时 previous 为空。
            if (firstOnly)
                break;
        }
        return originalSize - m_size;
    }

    // 把另一条链整体接到末尾。两条链都有尾指针，拼接和接管末节点均为 O(1)。
    void appendChain(SinglyLinkedList &other) noexcept
    {
        if (other.empty())
            return;
        auto &link = m_tail ? m_tail->next : m_head;
        link = std::move(other.m_head);
        m_tail = std::exchange(other.m_tail, nullptr);
        m_size += std::exchange(other.m_size, 0);
    }

    // 长度至少为 2。根据已维护的长度找到左段末尾，移交其 next 即切断两段。
    // 左段保留原头，右段接管原尾。奇数长度时右段多一个节点，二者都严格变短。
    SinglyLinkedList splitRightHalf() noexcept
    {
        const auto leftSize = m_size / 2;
        Node *leftTail = m_head.get();
        for (std::size_t i = 1; i < leftSize; ++i)
            leftTail = leftTail->next.get();

        SinglyLinkedList right;
        right.m_head = std::move(leftTail->next);
        right.m_tail = m_tail;
        right.m_size = m_size - leftSize;
        m_tail = leftTail;
        m_size = leftSize;
        return right;
    }

    template<typename Compare>
    void sortChain(Compare &before)
    {
        if (m_size < 2)
            return; // 空链和单节点天然有序，也是递归终点。

        auto right = splitRightHalf();
        try {
            // 左段仍在当前对象内。先将两段独立排好，再线性合并。
            sortChain(before);
            right.sortChain(before);
            mergeSorted(right, before);
        } catch (...) {
            // 比较器抛异常时收回未合并节点。顺序可能改变，但所有权、长度和尾部仍有效。
            appendChain(right);
            throw;
        }
    }

    template<typename Compare>
    void mergeSorted(SinglyLinkedList &right, Compare &before)
    {
        // link 之前是已确定的有序前缀。仅当右首严格更小时，将它插到左首前面。
        // 相等时先保留左首，保证原有相对顺序。每轮恰好确定一个位置。
        auto *link = &m_head;
        while (*link && !right.empty()) {
            if (before(std::as_const(right.m_head->value), std::as_const((*link)->value))) {
                auto node = right.takeHead();
                node->next = std::move(*link);
                *link = std::move(node);
                ++m_size;
            }
            link = &(*link)->next;
        }
        // 插在左节点前不会改变左尾。若左段先用完，拼上剩余右段并接管其尾指针。
        appendChain(right);
    }

    std::unique_ptr<Node> m_head;
    Node *m_tail = nullptr;
    std::size_t m_size = 0;
};

} // namespace rail
