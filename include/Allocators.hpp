#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <vector>

class ArenaResource {
    static constexpr std::size_t chunkSize = 64 * 1024;
    std::vector<std::unique_ptr<std::byte[]>> chunks_;
    std::byte* current_ = nullptr;
    std::size_t remaining_ = 0;
    std::size_t reserved_ = 0;

public:
    ArenaResource() = default;
    ArenaResource(const ArenaResource&) = delete;
    ArenaResource& operator=(const ArenaResource&) = delete;

    void* allocate(std::size_t size, std::size_t alignment) {
        if (!alignment || (alignment & (alignment - 1)))
            throw std::invalid_argument("Invalid alignment");
        size = std::max(size, std::size_t{1});
        void* ptr = current_;
        auto space = remaining_;
        if (!ptr || !std::align(alignment, size, ptr, space)) {
            if (size > std::numeric_limits<std::size_t>::max() - alignment)
                throw std::bad_alloc();
            auto bytes = std::max(chunkSize, size + alignment);
            auto chunk = std::make_unique_for_overwrite<std::byte[]>(bytes);
            ptr = chunk.get();
            space = bytes;
            std::align(alignment, size, ptr, space);
            chunks_.push_back(std::move(chunk));
            reserved_ += bytes;
        }
        current_ = static_cast<std::byte*>(ptr) + size;
        remaining_ = space - size;
        return ptr;
    }

    void deallocate(void*) noexcept {}

    void reset() noexcept {
        chunks_.clear();
        current_ = nullptr;
        remaining_ = 0;
        reserved_ = 0;
    }

    std::size_t reserved_bytes() const noexcept { return reserved_; }
    ~ArenaResource() { reset(); }
};

class PoolResource {
    struct FreeNode { FreeNode* next; };

    class Bucket {
        std::size_t bytes_;
        std::size_t alignment_;
        std::size_t stride_;
        std::vector<void*> chunks_;
        FreeNode* free_ = nullptr;

    public:
        std::size_t reserved = 0;

        Bucket(std::size_t bytes, std::size_t alignment)
            : bytes_(bytes),
              alignment_(std::max(alignment, alignof(FreeNode))) {
            auto size = std::max(bytes, sizeof(FreeNode));
            if (size > std::numeric_limits<std::size_t>::max() - alignment_)
                throw std::bad_alloc();
            stride_ = (size + alignment_ - 1) & ~(alignment_ - 1);
        }

        bool matches(std::size_t bytes, std::size_t alignment) const {
            return bytes_ == bytes &&
                   alignment_ == std::max(alignment, alignof(FreeNode));
        }

        void* allocate() {
            if (!free_) {
                auto count = std::max(std::size_t{1}, 65536 / stride_);
                auto bytes = count * stride_;
                auto* chunk = static_cast<std::byte*>(
                    ::operator new(bytes, std::align_val_t(alignment_)));
                try {
                    chunks_.push_back(chunk);
                } catch (...) {
                    ::operator delete(chunk, std::align_val_t(alignment_));
                    throw;
                }
                reserved += bytes;
                for (std::size_t i = 0; i < count; ++i)
                    deallocate(chunk + i * stride_);
            }
            auto* slot = free_;
            free_ = free_->next;
            std::destroy_at(slot);
            return slot;
        }

        void deallocate(void* ptr) noexcept {
            free_ = std::construct_at(static_cast<FreeNode*>(ptr),
                                      FreeNode{free_});
        }

        ~Bucket() {
            for (auto* ptr : chunks_)
                ::operator delete(ptr, std::align_val_t(alignment_));
        }
    };

    std::vector<std::unique_ptr<Bucket>> buckets_;

public:
    void* allocate(std::size_t bytes, std::size_t alignment) {
        for (auto& bucket : buckets_)
            if (bucket->matches(bytes, alignment))
                return bucket->allocate();
        buckets_.push_back(std::make_unique<Bucket>(bytes, alignment));
        return buckets_.back()->allocate();
    }

    void deallocate(void* ptr, std::size_t bytes, std::size_t alignment) noexcept {
        if (!ptr) return;
        for (auto& bucket : buckets_) {
            if (bucket->matches(bytes, alignment)) {
                bucket->deallocate(ptr);
                return;
            }
        }
        std::terminate();
    }

    std::size_t reserved_bytes() const noexcept {
        std::size_t total = 0;
        for (const auto& bucket : buckets_) total += bucket->reserved;
        return total;
    }
};

template<class T, class Resource>
class BasicAllocator {
    template<class, class> friend class BasicAllocator;
    std::shared_ptr<Resource> resource_;

public:
    using value_type = T;
    using is_always_equal = std::false_type;
    using propagate_on_container_copy_assignment = std::true_type;
    using propagate_on_container_move_assignment = std::true_type;
    using propagate_on_container_swap = std::true_type;

    template<class U>
    struct rebind { using other = BasicAllocator<U, Resource>; };

    BasicAllocator() : resource_(std::make_shared<Resource>()) {}

    BasicAllocator(const BasicAllocator&) noexcept = default;
    BasicAllocator& operator=(const BasicAllocator&) noexcept = default;

    template<class U>
    BasicAllocator(const BasicAllocator<U, Resource>& other) noexcept
        : resource_(other.resource_) {}

    T* allocate(std::size_t n = 1) {
        if (n > std::numeric_limits<std::size_t>::max() / sizeof(T))
            throw std::bad_array_new_length();
        return static_cast<T*>(resource_->allocate(n * sizeof(T), alignof(T)));
    }

    void deallocate(T* ptr, std::size_t n = 1) noexcept {
        if constexpr (std::is_same_v<Resource, ArenaResource>)
            resource_->deallocate(ptr);
        else
            resource_->deallocate(ptr, n * sizeof(T), alignof(T));
    }

    void* allocate(std::size_t size, std::size_t alignment)
        requires std::is_same_v<Resource, ArenaResource> {
        return resource_->allocate(size, alignment);
    }

    void reset() noexcept requires std::is_same_v<Resource, ArenaResource> {
        resource_->reset();
    }

    const std::shared_ptr<Resource>& resource() const noexcept {
        return resource_;
    }

    template<class U>
    bool operator==(const BasicAllocator<U, Resource>& other) const noexcept {
        return resource_ == other.resource_;
    }
};

template<class T>
using ArenaAllocator = BasicAllocator<T, ArenaResource>;

template<class T>
using PoolAllocator = BasicAllocator<T, PoolResource>;
