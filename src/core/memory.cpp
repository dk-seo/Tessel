#include "tessel/core/memory.hpp"

#include <cstdint>
#include <functional>
#include <iterator>
#include <limits>
#include <utility>

namespace tessel {

namespace {
constexpr std::size_t kArenaBaseAlignment = 64;

std::size_t normalize_alignment(std::size_t requested) {
    constexpr std::size_t kMaxPowerOfTwo = std::size_t{1} << (sizeof(std::size_t) * 8 - 1);
    std::size_t align = std::max(requested, alignof(void*));
    if (align > kMaxPowerOfTwo) {
        throw std::bad_alloc();
    }
    if (is_power_of_two(align)) {
        return align;
    }
    std::size_t pow2 = 1;
    while (pow2 < align) {
        pow2 <<= 1;
    }
    return pow2;
}
} // namespace

// ---------------------------------------------------------------------------
// LinearAllocator
// ---------------------------------------------------------------------------

LinearAllocator::LinearAllocator(std::size_t capacity_bytes)
    : capacity_(capacity_bytes) {
    if (capacity_ > 0) {
        buffer_ = static_cast<std::byte*>(
            ::operator new(capacity_, std::align_val_t{kArenaBaseAlignment}));
    }
}

LinearAllocator::~LinearAllocator() {
    if (buffer_) {
        ::operator delete(buffer_, std::align_val_t{kArenaBaseAlignment});
        buffer_ = nullptr;
    }
}

LinearAllocator::LinearAllocator(LinearAllocator&& other) noexcept
    : buffer_(std::exchange(other.buffer_, nullptr)),
      capacity_(std::exchange(other.capacity_, 0)),
      offset_(std::exchange(other.offset_, 0)),
      peak_used_(std::exchange(other.peak_used_, 0)) {}

LinearAllocator& LinearAllocator::operator=(LinearAllocator&& other) noexcept {
    if (this != &other) {
        if (buffer_) {
            ::operator delete(buffer_, std::align_val_t{kArenaBaseAlignment});
        }
        buffer_ = std::exchange(other.buffer_, nullptr);
        capacity_ = std::exchange(other.capacity_, 0);
        offset_ = std::exchange(other.offset_, 0);
        peak_used_ = std::exchange(other.peak_used_, 0);
    }
    return *this;
}

void* LinearAllocator::allocate(std::size_t size, std::size_t alignment) {
    if (!buffer_ || size == 0 || !is_power_of_two(alignment)) {
        return nullptr;
    }
    const std::uintptr_t base_addr = reinterpret_cast<std::uintptr_t>(buffer_);
    const std::uintptr_t current_addr = base_addr + offset_;
    const std::uintptr_t aligned_addr = align_up(current_addr, alignment);
    const std::size_t padding = static_cast<std::size_t>(aligned_addr - current_addr);

    if (padding > capacity_ - offset_ || size > capacity_ - offset_ - padding) {
        return nullptr;
    }

    offset_ += padding + size;
    peak_used_ = std::max(peak_used_, offset_);
    return reinterpret_cast<void*>(aligned_addr);
}

void LinearAllocator::rewind(Marker marker) noexcept {
    if (marker.offset <= offset_) {
        offset_ = marker.offset;
    }
}

void LinearAllocator::reset() noexcept {
    offset_ = 0;
}

// ---------------------------------------------------------------------------
// PoolAllocator
// ---------------------------------------------------------------------------

PoolAllocator::PoolAllocator(std::size_t block_size,
                             std::size_t blocks_per_page,
                             std::size_t block_alignment)
    : blocks_per_page_(std::max<std::size_t>(blocks_per_page, 1)),
      block_alignment_(normalize_alignment(block_alignment)) {
    const std::size_t min_size = std::max(block_size, sizeof(void*));
    if (min_size > std::numeric_limits<std::size_t>::max() - (block_alignment_ - 1)) {
        throw std::bad_alloc();
    }
    block_size_ = align_up(min_size, block_alignment_);
    if (blocks_per_page_ > std::numeric_limits<std::size_t>::max() / block_size_) {
        throw std::bad_alloc();
    }
}

PoolAllocator::~PoolAllocator() {
    release_pages();
}

PoolAllocator::PoolAllocator(PoolAllocator&& other) noexcept
    : block_size_(std::exchange(other.block_size_, 0)),
      blocks_per_page_(std::exchange(other.blocks_per_page_, 64)),
      block_alignment_(std::exchange(other.block_alignment_, alignof(std::max_align_t))),
      pages_(std::move(other.pages_)),
      free_head_(std::exchange(other.free_head_, nullptr)),
      active_(std::exchange(other.active_, 0)),
      peak_(std::exchange(other.peak_, 0)) {}

PoolAllocator& PoolAllocator::operator=(PoolAllocator&& other) noexcept {
    if (this != &other) {
        release_pages();
        block_size_ = std::exchange(other.block_size_, 0);
        blocks_per_page_ = std::exchange(other.blocks_per_page_, 64);
        block_alignment_ = std::exchange(other.block_alignment_, alignof(std::max_align_t));
        pages_ = std::move(other.pages_);
        free_head_ = std::exchange(other.free_head_, nullptr);
        active_ = std::exchange(other.active_, 0);
        peak_ = std::exchange(other.peak_, 0);
    }
    return *this;
}

void PoolAllocator::release_pages() noexcept {
    for (std::byte* page : pages_) {
        ::operator delete(page, std::align_val_t{block_alignment_});
    }
    pages_.clear();
    free_head_ = nullptr;
    active_ = 0;
}

void PoolAllocator::allocate_page() {
    // Grow capacity geometrically before allocating so insert() cannot throw and leak the page.
    if (pages_.size() == pages_.capacity()) {
        pages_.reserve(pages_.empty() ? 4 : pages_.capacity() * 2);
    }
    const std::size_t page_bytes = block_size_ * blocks_per_page_;
    std::byte* page = static_cast<std::byte*>(
        ::operator new(page_bytes, std::align_val_t{block_alignment_}));
    auto insert_pos = std::lower_bound(
        pages_.begin(), pages_.end(), page, std::less<const std::byte*>{});
    pages_.insert(insert_pos, page);

    // Chain blocks in reverse so the first allocated block is page[0].
    for (std::size_t i = blocks_per_page_; i > 0; --i) {
        std::byte* slot = page + (i - 1) * block_size_;
        ::new (slot) void*(free_head_);
        free_head_ = slot;
    }
}

void* PoolAllocator::allocate() {
    if (block_size_ == 0) {
        return nullptr;
    }
    if (!free_head_) {
        allocate_page();
    }
    void* slot = free_head_;
    free_head_ = *reinterpret_cast<void**>(slot);
    ++active_;
    peak_ = std::max(peak_, active_);
    return slot;
}

void PoolAllocator::deallocate(void* ptr) {
    if (!ptr || !owns(ptr)) {
        return;
    }
    deallocate_owned(ptr);
}

void PoolAllocator::deallocate_owned(void* ptr) noexcept {
    ::new (ptr) void*(free_head_);
    free_head_ = ptr;
    if (active_ > 0) {
        --active_;
    }
}

bool PoolAllocator::owns(const void* ptr) const noexcept {
    if (!ptr || block_size_ == 0 || pages_.empty()) {
        return false;
    }
    const std::byte* byte_ptr = static_cast<const std::byte*>(ptr);
    auto it = std::upper_bound(
        pages_.begin(), pages_.end(), byte_ptr, std::less<const std::byte*>{});
    if (it == pages_.begin()) {
        return false;
    }
    const std::byte* page = *std::prev(it);
    const std::uintptr_t addr = reinterpret_cast<std::uintptr_t>(byte_ptr);
    const std::uintptr_t start = reinterpret_cast<std::uintptr_t>(page);
    const std::size_t page_bytes = block_size_ * blocks_per_page_;
    if (addr >= start && (addr - start) < page_bytes) {
        return ((addr - start) % block_size_) == 0;
    }
    return false;
}

} // namespace tessel
