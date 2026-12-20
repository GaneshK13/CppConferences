#include <type_traits>

template <typename T>
class ArenaAllocator {
    Arena* arena_;

    template <typename U>
    friend class ArenaAllocator;

public:
    using value_type = T;

    // 1. Enable propagation on copy, move, and swap
    using propagate_on_container_copy_assignment = std::true_type;
    using propagate_on_container_move_assignment = std::true_type;
    using propagate_on_container_swap            = std::true_type;

    explicit ArenaAllocator(Arena* arena) noexcept : arena_(arena) {}

    template <typename U>
    ArenaAllocator(const ArenaAllocator<U>& other) noexcept : arena_(other.arena_) {}

    // 2. Control what happens on copy construction: OuterVec dst(src);
    ArenaAllocator select_on_container_copy_construction() const noexcept {
        // Propagate the same arena pointer to the new container
        return *this;
    }

    T* allocate(std::size_t n) {
        return static_cast<T*>(arena_->allocate(n * sizeof(T), alignof(T)));
    }

    void deallocate(T* p, std::size_t n) noexcept {
        arena_->deallocate(p, n * sizeof(T));
    }

    bool operator==(const ArenaAllocator& other) const noexcept {
        return arena_ == other.arena_;
    }
    bool operator!=(const ArenaAllocator& other) const noexcept {
        return !(*this == other);
    }
};

/*

Why These Traits Matter in Practice
------------------------------------

1. Avoiding Slow Moves (propagate_on_container_move_assignment)

	If you have two containers pointing to different arenas (arena_A and arena_B) and you execute vec_B = std::move(vec_A):
	• When false_type (Default): Because alloc_A != alloc_B and the allocator cannot propagate, vec_B cannot steal vec_A's memory pointer. Instead, it must allocate fresh memory in arena_B and move-construct every element one by one (O(N)).
	• When true_type: vec_B deallocates its existing memory in arena_B, copies alloc_A into itself, and steals vec_A's internal buffer pointer in O(1) time with zero allocations.

2. Preventing Undefined Behavior on Swap (propagate_on_container_swap)

	If you swap two containers backed by different arenas (std::swap(vec_A, vec_B)):
	• When false_type (Default): Swapping two containers whose allocators are unequal (alloc_A != alloc_B) is undefined behavior according to the C++ standard.
	• When true_type: Both the internal data pointers and the allocators are swapped cleanly in O(1) time.

3. Scoping Copies (select_on_container_copy_construction)

	• Returning *this makes a copy-constructed container (OuterVec copy = original;) share the exact same Arena*.
	• In contrast, std::pmr::polymorphic_allocator returns a default-constructed allocator (pointing to std::pmr::get_default_resource()) here so that copies don't unexpectedly exhaust a local stack arena.


------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------



Interaction with std::scoped_allocator_adaptor
--------------------------------------------------

std::scoped_allocator_adaptor automatically inherits propagate_on_container_* and select_on_container_copy_construction from its OuterAlloc (and propagates them recursively to InnerAllocs...). You do not need to write any extra wrapper code for scoped_allocator_adaptor to respect these traits.



-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------


Common lifetime pitfalls when moving or swapping containers backed by stack arenas?
-----------------------------------------------------------------------------------



Enabling propagate_on_container_* turns moves and swaps into O(1) pointer transfers, which introduces a critical hazard: a container can outlive the stack arena its stolen pointer references.
When an allocator holds a raw pointer (Arena*) to a stack-allocated buffer, any operation that transfers or shares that allocator decouples the container's lifetime from the stack frame's lifetime.


1. Escaping Scope via Move Assignment or Swap

	If an outer-scope container steals memory from an inner-scope container backed by a local stack buffer, the outer container immediately holds a dangling pointer once the inner block exits.

		OuterVec global_vec(&heap_arena);
		{
			// Local stack arena inside an inner scope
			alignas(std::max_align_t) char local_buf[1024];
			Arena local_arena(local_buf, sizeof(local_buf));
			OuterVec local_vec(ArenaAllocator<InnerVec>(&local_arena));

			local_vec.emplace_back();
			local_vec[0].emplace_back("Data living on the local stack frame");

			// DANGER: propagate_on_container_move_assignment = true_type
			// global_vec steals local_vec's pointer to `local_buf`!
			global_vec = std::move(local_vec); 

		} // <--- `local_buf` and `local_arena` are destroyed here!

		// Undefined Behavior: reads from reclaimed stack memory
		std::cout << global_vec[0][0] << "\n"; 

	Swapping (std::swap(global_vec, local_vec)) causes the exact same bug in reverse: global_vec walks away with local_buf's pointer.


2. Returning a Container by Value (NRVO / Move)
	
	Returning a container backed by a function-local stack arena from a function always produces a dangling pointer—even with Named Return Value Optimization (NRVO)—because the buffer lives on the callee's stack frame.
	
		OuterVec build_data()
		{
			alignas(std::max_align_t) char buf[2048];
			Arena arena(buf, sizeof(buf));
			OuterVec vec(ArenaAllocator<InnerVec>(&arena));
			
			vec.emplace_back();
			return vec; // <--- `buf` is destroyed on return; caller gets a dangling pointer
		}


3. Nested Container Mismatch (The "Trojan Horse" Element)

	With std::scoped_allocator_adaptor, if you insert an already-constructed inner container that uses a different (shorter-lived) arena into a long-lived outer container:
	
		OuterVec long_lived_outer(&long_lived_arena);
		{
			char short_buf[1024];
			Arena short_arena(short_buf, sizeof(short_buf));
			InnerVec short_inner(ArenaAllocator<ArenaString>(&short_arena));
			short_inner.emplace_back("Short-lived string");

			// If InnerVec's allocator propagates on move, `long_lived_outer[0]`
			// keeps `short_arena` instead of adopting `long_lived_arena`!
			long_lived_outer.push_back(std::move(short_inner));
		} // <--- `long_lived_outer[0]` now dangles!

	Note: std::scoped_allocator_adaptor::construct attempts to pass the outer allocator to the inner container's move constructor (InnerVec(InnerVec&&, const InnerAlloc&)). Because the allocators are unequal (short_arena != long_lived_arena), the STL forces an element-by-element reallocation into long_lived_arena. However, if you later assign long_lived_outer[0] = std::move(short_inner), propagate_on_container_move_assignment = true_type overrides that protection and steals the pointer.
	

4. Destruction Order Within the Same Scope

	C++ destroys local variables in the reverse order of their declaration. If you declare the container before the stack buffer/arena in the same scope, the arena is destroyed while the container is still alive.
	
		void process()
		{
			// WRONG ORDER:
			OuterVec vec(nullptr); // 1. Constructed first -> Destroyed LAST
			char buf[1024];        // 2. Constructed second -> Destroyed FIRST
			Arena arena(buf, sizeof(buf));
			
			vec = OuterVec(ArenaAllocator<InnerVec>(&arena));
			// When `process()` exits, `arena` and `buf` die BEFORE `vec.~OuterVec()` runs!
		}

	Even if Arena::deallocate() is a no-op, vec's destructor still reads its internal pointer (allocated inside buf) to run destructors on its InnerVec and ArenaString elements—accessing dead stack memory.


How to Prevent These Pitfalls
------------------------------
	• Keep propagate_on_container_* = std::false_type for stack-bound arenas: This is why std::pmr::polymorphic_allocator sets all propagation traits to false_type by default. When false_type is used, moving or swapping across different arenas triggers an explicit copy/move of the elements into the destination's arena instead of stealing pointers across stack frames.
	• Declare Buffer → Arena → Container in strict order: Always ensure the raw char[] buffer is declared first, followed by the Arena object, and finally any containers using it.
	• Add a debug poison flag to Arena: In debug builds (#ifndef NDEBUG), set a bool alive_ = true flag on Arena, flip it to false in ~Arena(), and assert(arena_->alive_) inside allocate() and deallocate() to catch destruction-order bugs immediately.





-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
-------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

*/