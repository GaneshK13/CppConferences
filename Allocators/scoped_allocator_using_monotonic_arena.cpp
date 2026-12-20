#include <iostream>
#include <memory>
#include <scoped_allocator>
#include <string>
#include <vector>
#include <cstddef>
#include <new>

// 1. Simple Stateful Monotonic Arena
class Arena {
    char* buffer_;
    std::size_t capacity_;
    std::size_t offset_ = 0;

public:
    Arena(char* buffer, std::size_t capacity) noexcept
        : buffer_(buffer), capacity_(capacity) {}

    void* allocate(std::size_t bytes, std::size_t alignment) {
        // Align the current pointer
        void* ptr = buffer_ + offset_;
        std::size_t space = capacity_ - offset_;
        if (std::align(alignment, bytes, ptr, space) == nullptr) {
            throw std::bad_alloc();
        }
        offset_ = static_cast<char*>(ptr) - buffer_ + bytes;
        std::cout << "[Arena] Allocated " << bytes << " bytes (Total used: " << offset_ << ")\n";
        return ptr;
    }

    void deallocate(void*, std::size_t) noexcept {
        // Monotonic arenas typically no-op on individual deallocations
    }

    std::size_t bytes_used() const noexcept { return offset_; }
};

// 2. C++11/17/20 Minimal Stateful Allocator Wrapper
template <typename T>
class ArenaAllocator {
    Arena* arena_;

    // Allow rebind constructor to access private arena_ pointer
    template <typename U>
    friend class ArenaAllocator;

public:
    using value_type = T;

    explicit ArenaAllocator(Arena* arena) noexcept : arena_(arena) {}

    // Rebinding copy constructor (required by STL containers)
    template <typename U>
    ArenaAllocator(const ArenaAllocator<U>& other) noexcept : arena_(other.arena_) {}

    T* allocate(std::size_t n) {
        return static_cast<T*>(arena_->allocate(n * sizeof(T), alignof(T)));
    }

    void deallocate(T* p, std::size_t n) noexcept {
        arena_->deallocate(p, n * sizeof(T));
    }

    // Equality operators: two allocators are equal if they point to the same Arena
    bool operator==(const ArenaAllocator& other) const noexcept {
        return arena_ == other.arena_;
    }
    bool operator!=(const ArenaAllocator& other) const noexcept {
        return !(*this == other);
    }
};

// 3. Container Aliases using scoped_allocator_adaptor
using ArenaString = std::basic_string<
    char, 
    std::char_traits<char>, 
    ArenaAllocator<char>
>;

using InnerVec = std::vector<
    ArenaString, 
    std::scoped_allocator_adaptor<ArenaAllocator<ArenaString>>
>;

using OuterVec = std::vector<
    InnerVec, 
    std::scoped_allocator_adaptor<ArenaAllocator<InnerVec>>
>;

int main() {
    // Allocate a 4KB buffer on the stack
    alignas(std::max_align_t) char stack_buffer[4096];
    Arena arena(stack_buffer, sizeof(stack_buffer));

    // Create the stateful allocator pointing to our stack arena
    ArenaAllocator<InnerVec> alloc(&arena);

    // Pass the allocator ONCE to the outermost container
    OuterVec matrix(alloc);

    std::cout << "--- Adding outer vector row ---\n";
    matrix.emplace_back(); // Automatically injects `alloc` into InnerVec!

    std::cout << "--- Adding long strings (bypassing SSO) ---\n";
    // Long enough to avoid Small String Optimization (SSO) so it hits the arena
    matrix[0].emplace_back("This is a long string that forces dynamic allocation in the arena");
    matrix[0].emplace_back("Another long string automatically using the exact same stack arena!");

    std::cout << "\nStored text:\n";
    for (const auto& str : matrix[0]) {
        std::cout << "  -> " << str << "\n";
    }
    std::cout << "Final Arena Usage: " << arena.bytes_used() << " / 4096 bytes\n";

    return 0;
}
