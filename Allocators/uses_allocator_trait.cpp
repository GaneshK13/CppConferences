#include <iostream>
#include <memory>
#include <scoped_allocator>
#include <string>
#include <vector>
#include <utility>

// (Assuming Arena and ArenaAllocator<T> from the previous example are defined)

using ArenaString = std::basic_string<char, std::char_traits<char>, ArenaAllocator<char>>;

template <typename T>
using ArenaVec = std::vector<T, std::scoped_allocator_adaptor<ArenaAllocator<T>>>;

struct Order {
    // 1. Opt-in trait: tells std::uses_allocator this struct accepts an allocator
    using allocator_type = ArenaAllocator<char>;

    int id;
    ArenaString symbol;
    ArenaVec<double> prices;

    // 2A. Standard constructor (when NOT constructed via an allocator-aware container)
    Order(int order_id, std::string_view sym, const allocator_type& alloc)
        : id(order_id),
          symbol(sym, alloc),      // Pass allocator to ArenaString
          prices(alloc) {}         // Pass allocator to ArenaVec (rebinds automatically)

    // 2B. Leading-allocator constructor (called by std::scoped_allocator_adaptor::emplace_back)
    Order(std::allocator_arg_t, const allocator_type& alloc, int order_id, std::string_view sym)
        : Order(order_id, sym, alloc) {}

    // 3. Allocator-extended Copy Constructor
    // Required so copying an Order inside a vector uses the vector's allocator, not the source's!
    Order(const Order& other, const allocator_type& alloc)
        : id(other.id),
          symbol(other.symbol, alloc),
          prices(other.prices, alloc) {}

    Order(std::allocator_arg_t, const allocator_type& alloc, const Order& other)
        : Order(other, alloc) {}

    // 4. Allocator-extended Move Constructor
    // Required so moving an Order between containers with different arenas reallocates safely
    Order(Order&& other, const allocator_type& alloc)
        : id(other.id),
          symbol(std::move(other.symbol), alloc),
          prices(std::move(other.prices), alloc) {}

    Order(std::allocator_arg_t, const allocator_type& alloc, Order&& other)
        : Order(std::move(other), alloc) {}

    // Standard copy/move constructors and assignment operators
    Order(const Order&) = default;
    Order(Order&&) noexcept = default;
    Order& operator=(const Order&) = default;
    Order& operator=(Order&&) noexcept = default;
};

int main() {
    alignas(std::max_align_t) char buffer[4096];
    Arena arena(buffer, sizeof(buffer));

    using OrderBook = std::vector<Order, std::scoped_allocator_adaptor<ArenaAllocator<Order>>>;
    
    // Pass the allocator once to the outer vector
    OrderBook book(ArenaAllocator<Order>(&arena));

    // scoped_allocator_adaptor automatically injects `std::allocator_arg, alloc`!
    book.emplace_back(101, "RELIANCE-LONG-TICKER-SYMBOL-TEST");
    book[0].prices.push_back(2950.50);
    book[0].prices.push_back(2955.00);

    std::cout << "Order " << book[0].id << " (" << book[0].symbol << ") "
              << "allocated in arena. Total bytes used: " << arena.bytes_used() << "\n";
}



/*

How to implement uses-allocator construction for a custom C++ struct so it works seamlessly with this arena?
------------------------------------------------------------------------------------------------------------

To make a custom struct work seamlessly with std::scoped_allocator_adaptor and your ArenaAllocator, you opt into uses-allocator construction.
When std::scoped_allocator_adaptor::construct() builds your struct inside a container, it checks std::uses_allocator<YourStruct, Alloc>::value. If true, it automatically injects the container's allocator into your struct's constructors so your struct can pass it down to its own internal members (like strings or vectors).




The Two Requirements

1. Expose using allocator_type = ...;: Define a public type alias named allocator_type inside your struct. std::uses_allocator automatically detects this and evaluates to true.
2. Provide allocator-aware constructors: Implement constructors that accept the allocator using one of two standard C++ conventions:
	• Trailing-allocator convention: MyStruct(Args..., const allocator_type& alloc)
	• Leading-allocator convention: MyStruct(std::allocator_arg_t, const allocator_type& alloc, Args...) (often preferred because it prevents constructor ambiguity)



Above is a custom Order struct containing an ArenaString and an ArenaVec<int>. Because Order implements uses-allocator construction, pushing an Order into an OrderBook vector automatically routes all nested allocations into the stack Arena.

• Rule of Five + Allocator Constructors: If you forget the allocator-extended copy/move constructors (Order(const Order&, const allocator_type&) and Order(Order&&, const allocator_type&)), std::scoped_allocator_adaptor will fall back to your default copy/move constructor when the std::vector grows and reallocates. That would copy the old allocator instead of using the target container's allocator.

------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------

*/