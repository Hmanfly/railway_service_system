// 单向链式 FIFO 队列。队尾入、队首出，删除指定项不打乱其余项的提交顺序。
#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <utility>

namespace rail {

template<typename T>
class LinkedQueue {
    struct Node {
        explicit Node(T &&item) : value(std::move(item)) {}

        T value;
        std::unique_ptr<Node> next;
    };

public:
    LinkedQueue() = default;
    ~LinkedQueue() { clear(); }

    LinkedQueue(const LinkedQueue &) = delete;
    LinkedQueue &operator=(const LinkedQueue &) = delete;

    LinkedQueue(LinkedQueue &&other) noexcept
        : m_front(std::move(other.m_front)),
          m_rear(std::exchange(other.m_rear, nullptr)),
          m_size(std::exchange(other.m_size, 0))
    {
    }

    LinkedQueue &operator=(LinkedQueue &&other) noexcept
    {
        if (this != &other) {
            clear();
            m_front = std::move(other.m_front);
            m_rear = std::exchange(other.m_rear, nullptr);
            m_size = std::exchange(other.m_size, 0);
        }
        return *this;
    }

    [[nodiscard]] bool empty() const noexcept { return m_size == 0; }
    [[nodiscard]] std::size_t size() const noexcept { return m_size; }

    // 队尾直接指向最后一个节点，空队列的首个元素同时成为队首和队尾。
    void enqueue(T value)
    {
        auto node = std::make_unique<Node>(std::move(value));
        auto &link = m_rear ? m_rear->next : m_front;
        link = std::move(node);
        m_rear = link.get();
        ++m_size;
    }

    // 空队列返回空值。先取出最早入队的元素，再让第二个节点接替队首，O(1)。
    [[nodiscard]] std::optional<T> dequeue()
    {
        if (empty())
            return std::nullopt;
        std::optional<T> result(std::in_place, std::move_if_noexcept(m_front->value));
        unlink(m_front, nullptr);
        return result;
    }

    // 借用队首元素，不转移所有权。空队列返回 nullptr，删掉该元素后指针失效。
    [[nodiscard]] T *front() noexcept
    {
        return m_front ? std::addressof(m_front->value) : nullptr;
    }

    [[nodiscard]] const T *front() const noexcept
    {
        return m_front ? std::addressof(m_front->value) : nullptr;
    }

    // 元素本身为编号时可直接比较。复合记录由调用方指定编号字段或取值函数。
    bool removeByID(const T &id)
    {
        return removeByID(id, [](const T &item) -> const T & { return item; });
    }

    template<typename ID, typename GetID>
    bool removeByID(const ID &id, GetID getID)
    {
        const auto matches = [&](const T &item) { return std::invoke(getID, item) == id; };
        return eraseMatching(matches, true) != 0;
    }

    // 按原顺序扫描一次，删除所有满足条件的元素，返回删除数量。
    template<typename Predicate>
    std::size_t removeIf(Predicate matches)
    {
        return eraseMatching(matches, false);
    }

    // FIFO 保留了候补的提交顺序。遍历可越过暂不可满足的项，无需出队再插回。
    // 兑现条件属于服务层。回调执行期间不允许改变本队列的结构。
    template<typename Visitor>
    void forEach(Visitor visit)
    {
        for (Node *node = m_front.get(); node; node = node->next.get())
            visit(node->value);
    }

    template<typename Visitor>
    void forEach(Visitor visit) const
    {
        for (const Node *node = m_front.get(); node; node = node->next.get())
            visit(node->value);
    }

    void clear() noexcept
    {
        // 迭代摘除队首，避免长链析构时递归释放整个后缀。
        while (m_front)
            unlink(m_front, nullptr);
    }

private:
    // link 是队首或前驱的 next。若没有后继，前驱接替队尾。
    // 删除唯一节点时，link 即 m_front，previous 为空，队首、队尾同时归空。
    void unlink(std::unique_ptr<Node> &link, Node *previous) noexcept
    {
        auto removed = std::move(link);
        link = std::move(removed->next);
        if (!link)
            m_rear = previous;
        --m_size;
    }

    template<typename Predicate>
    std::size_t eraseMatching(Predicate &matches, bool firstOnly)
    {
        const auto originalSize = m_size;
        Node *previous = nullptr;
        auto *link = &m_front;
        while (*link) {
            if (matches(std::as_const((*link)->value))) {
                unlink(*link, previous);
                if (firstOnly)
                    break;
                // 后继占据刚腾出的连接位置，下一轮仍检查同一个 link。
            } else {
                previous = link->get();
                link = &previous->next;
            }
        }
        return originalSize - m_size;
    }

    std::unique_ptr<Node> m_front;
    Node *m_rear = nullptr;
    std::size_t m_size = 0;
};

} // namespace rail
