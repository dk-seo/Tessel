#pragma once

#include "tessel/core/types.hpp"

#include <algorithm>
#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

namespace tessel {

constexpr bool is_power_of_two(std::size_t n) noexcept {
    return n > 0 && (n & (n - 1)) == 0;
}

constexpr std::size_t align_up(std::size_t value, std::size_t alignment) noexcept {
    return (value + (alignment - 1)) & ~(alignment - 1);
}

// Bump / frame arena allocator backed by a single cache-line-aligned buffer.
// Allocations are O(1) and freed together via rewind() or reset().
class LinearAllocator {
public:
    struct Marker {
        std::size_t offset = 0;
    };

    explicit LinearAllocator(std::size_t capacity_bytes);
    ~LinearAllocator();

    LinearAllocator(const LinearAllocator&) = delete;
    LinearAllocator& operator=(const LinearAllocator&) = delete;
    LinearAllocator(LinearAllocator&& other) noexcept;
    LinearAllocator& operator=(LinearAllocator&& other) noexcept;

    void* allocate(std::size_t size, std::size_t alignment = alignof(std::max_align_t));

    template <typename T, typename... Args>
    T* make(Args&&... args) {
        void* mem = allocate(sizeof(T), alignof(T));
        if (!mem) {
            return nullptr;
        }
        return ::new (mem) T(std::forward<Args>(args)...);
    }

    template <typename T>
    T* allocate_array(std::size_t count) {
        static_assert(std::is_trivially_destructible_v<T>,
                      "LinearAllocator::allocate_array requires trivially destructible types");
        if (count == 0 || count > remaining() / sizeof(T)) {
            return nullptr;
        }
        void* mem = allocate(sizeof(T) * count, alignof(T));
        return static_cast<T*>(mem);
    }

    Marker mark() const noexcept { return Marker{offset_}; }
    void rewind(Marker marker) noexcept;
    void reset() noexcept;

    std::size_t used() const noexcept { return offset_; }
    std::size_t capacity() const noexcept { return capacity_; }
    std::size_t remaining() const noexcept { return capacity_ - offset_; }
    std::size_t peak_used() const noexcept { return peak_used_; }

private:
    std::byte* buffer_ = nullptr;
    std::size_t capacity_ = 0;
    std::size_t offset_ = 0;
    std::size_t peak_used_ = 0;
};

// Paged fixed-block allocator with an intrusive O(1) free list.
// Growing adds a new page without moving or invalidating existing blocks.
class PoolAllocator {
public:
    explicit PoolAllocator(std::size_t block_size,
                           std::size_t blocks_per_page = 64,
                           std::size_t block_alignment = alignof(std::max_align_t));
    ~PoolAllocator();

    PoolAllocator(const PoolAllocator&) = delete;
    PoolAllocator& operator=(const PoolAllocator&) = delete;
    PoolAllocator(PoolAllocator&& other) noexcept;
    PoolAllocator& operator=(PoolAllocator&& other) noexcept;

    void* allocate();
    void deallocate(void* ptr);
    bool owns(const void* ptr) const noexcept;

    std::size_t block_size() const noexcept { return block_size_; }
    std::size_t blocks_per_page() const noexcept { return blocks_per_page_; }
    std::size_t block_alignment() const noexcept { return block_alignment_; }
    std::size_t page_count() const noexcept { return pages_.size(); }
    std::size_t capacity_blocks() const noexcept { return pages_.size() * blocks_per_page_; }
    std::size_t active_allocations() const noexcept { return active_; }
    std::size_t peak_allocations() const noexcept { return peak_; }

private:
    template <typename U>
    friend class ObjectPool;

    void deallocate_owned(void* ptr) noexcept;
    void allocate_page();
    void release_pages() noexcept;

    std::size_t block_size_ = 0;
    std::size_t blocks_per_page_ = 64;
    std::size_t block_alignment_ = alignof(std::max_align_t);
    std::vector<std::byte*> pages_; // kept sorted by address for O(log P) owns()
    void* free_head_ = nullptr;
    std::size_t active_ = 0;
    std::size_t peak_ = 0;
};

// Typed object-lifetime wrapper around PoolAllocator using placement new.
template <typename T>
class ObjectPool {
public:
    explicit ObjectPool(std::size_t blocks_per_page = 64)
        : pool_(sizeof(T), blocks_per_page, alignof(T)) {}

    template <typename... Args>
    T* create(Args&&... args) {
        void* mem = pool_.allocate();
        if (!mem) {
            throw std::bad_alloc();
        }
        try {
            return ::new (mem) T(std::forward<Args>(args)...);
        } catch (...) {
            pool_.deallocate_owned(mem);
            throw;
        }
    }

    void destroy(T* ptr) {
        if (!ptr || !pool_.owns(ptr)) {
            return;
        }
        ptr->~T();
        pool_.deallocate_owned(ptr);
    }

    bool owns(const T* ptr) const noexcept { return pool_.owns(ptr); }
    std::size_t active_count() const noexcept { return pool_.active_allocations(); }
    std::size_t peak_count() const noexcept { return pool_.peak_allocations(); }
    std::size_t page_count() const noexcept { return pool_.page_count(); }
    std::size_t capacity() const noexcept { return pool_.capacity_blocks(); }

private:
    PoolAllocator pool_;
};

} // namespace tessel
