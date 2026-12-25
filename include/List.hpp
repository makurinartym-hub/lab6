#pragma once

#include <cstddef>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

template <typename T, typename Allocator = std::allocator<T>>
class List {
    struct Node {
        T value;
        Node* prev = nullptr;
        Node* next = nullptr;
    };

    using NodeAllocator = typename std::allocator_traits<Allocator>::template rebind_alloc<Node>;
    using Traits = std::allocator_traits<NodeAllocator>;
    NodeAllocator allocator_;

    template <bool IsConst>
    class BasicIterator {
        friend class List;
        template <bool>
        friend class BasicIterator;

        const List* list_ = nullptr;
        Node* node_ = nullptr;

        BasicIterator(const List* list, Node* node) : list_(list), node_(node) {}

    public:
        using iterator_category = std::bidirectional_iterator_tag;
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using reference = std::conditional_t<IsConst, const T&, T&>;
        using pointer = std::conditional_t<IsConst, const T*, T*>;

        BasicIterator() = default;

        template <bool OtherConst>
        requires (IsConst && !OtherConst)
        BasicIterator(const BasicIterator<OtherConst>& other)
            : list_(other.list_), node_(other.node_) {}

        reference operator*() const {
            return node_->value;
        }

        pointer operator->() const {
            return std::addressof(node_->value);
        }

        BasicIterator& operator++() {
            node_ = node_->next;
            return *this;
        }

        BasicIterator operator++(int) {
            BasicIterator old = *this;
            ++(*this);
            return old;
        }

        BasicIterator& operator--() {
            if (node_ == nullptr) {
                node_ = list_->tail_;
            } else {
                node_ = node_->prev;
            }
            return *this;
        }

        BasicIterator operator--(int) {
            BasicIterator old = *this;
            --(*this);
            return old;
        }

        template <bool OtherConst>
        bool operator==(const BasicIterator<OtherConst>& other) const {
            return list_ == other.list_ && node_ == other.node_;
        }
    };

public:
    using iterator = BasicIterator<false>;
    using const_iterator = BasicIterator<true>;

    List() = default;
    explicit List(const Allocator& alloc) : allocator_(alloc) {}

    List(const List& other) : allocator_(Traits::select_on_container_copy_construction(other.allocator_)) {
        List copy{Allocator(allocator_)};
        for (const T& value : other) {
            copy.push_back(value);
        }
        swap_nodes(copy);
    }

    List(List&& other) noexcept : allocator_(other.allocator_) {
        take_nodes(other);
    }

    ~List() {
        clear();
    }

    List& operator=(const List& other) {
        if (this != &other) {
            List copy(other);
            swap(copy);
        }
        return *this;
    }

    List& operator=(List&& other) noexcept {
        if (this != &other) {
            clear();
            allocator_ = other.allocator_;
            take_nodes(other);
        }
        return *this;
    }

    void swap(List& other) noexcept {
        std::swap(allocator_, other.allocator_);
        swap_nodes(other);
    }

    bool empty() const noexcept {
        return size_ == 0;
    }

    std::size_t size() const noexcept {
        return size_;
    }

    T& front() {
        check_not_empty();
        return head_->value;
    }

    const T& front() const {
        check_not_empty();
        return head_->value;
    }

    T& back() {
        check_not_empty();
        return tail_->value;
    }

    const T& back() const {
        check_not_empty();
        return tail_->value;
    }

    void push_front(const T& value) {
        insert(begin(), value);
    }

    void push_front(T&& value) {
        insert(begin(), std::move(value));
    }

    void push_back(const T& value) {
        insert(end(), value);
    }

    void push_back(T&& value) {
        insert(end(), std::move(value));
    }

    void pop_front() noexcept {
        if (head_ != nullptr) {
            erase(begin());
        }
    }

    void pop_back() noexcept {
        if (tail_ != nullptr) {
            erase(const_iterator(this, tail_));
        }
    }

    iterator insert(const_iterator pos, const T& value) {
        check_position(pos);
        Node* node = make_node(value);
        link_before(pos.node_, node);
        return iterator(this, node);
    }

    iterator insert(const_iterator pos, T&& value) {
        check_position(pos);
        Node* node = make_node(std::move_if_noexcept(value));
        link_before(pos.node_, node);
        return iterator(this, node);
    }

    iterator erase(const_iterator pos) {
        check_position(pos);
        if (pos.node_ == nullptr) {
            return end();
        }

        Node* node = pos.node_;
        Node* next = node->next;

        if (node->prev != nullptr) {
            node->prev->next = next;
        } else {
            head_ = next;
        }

        if (next != nullptr) {
            next->prev = node->prev;
        } else {
            tail_ = node->prev;
        }

        Traits::destroy(allocator_, node);
        Traits::deallocate(allocator_, node, 1);
        --size_;
        return iterator(this, next);
    }

    void clear() noexcept {
        while (!empty()) {
            pop_front();
        }
    }

    iterator begin() noexcept {
        return iterator(this, head_);
    }

    iterator end() noexcept {
        return iterator(this, nullptr);
    }

    const_iterator begin() const noexcept {
        return const_iterator(this, head_);
    }

    const_iterator end() const noexcept {
        return const_iterator(this, nullptr);
    }

    const_iterator cbegin() const noexcept {
        return begin();
    }

    const_iterator cend() const noexcept {
        return end();
    }

private:
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    std::size_t size_ = 0;

    template<class U>
    Node* make_node(U&& value) {
        Node* node = Traits::allocate(allocator_, 1);
        try {
            Traits::construct(allocator_, node, std::forward<U>(value));
        } catch (...) {
            Traits::deallocate(allocator_, node, 1);
            throw;
        }
        return node;
    }

    void check_not_empty() const {
        if (empty()) {
            throw std::out_of_range("List is empty");
        }
    }

    void check_position(const_iterator pos) const {
        if (pos.list_ != this) {
            throw std::invalid_argument("Iterator belongs to another list");
        }
    }

    void link_before(Node* pos, Node* node) noexcept {
        node->next = pos;
        if (pos == nullptr) {
            node->prev = tail_;
        } else {
            node->prev = pos->prev;
        }

        if (node->prev != nullptr) {
            node->prev->next = node;
        } else {
            head_ = node;
        }

        if (pos != nullptr) {
            pos->prev = node;
        } else {
            tail_ = node;
        }

        ++size_;
    }

    void take_nodes(List& other) noexcept {
        head_ = other.head_;
        tail_ = other.tail_;
        size_ = other.size_;

        other.head_ = nullptr;
        other.tail_ = nullptr;
        other.size_ = 0;
    }

    void swap_nodes(List& other) noexcept {
        std::swap(head_, other.head_);
        std::swap(tail_, other.tail_);
        std::swap(size_, other.size_);
    }
};
