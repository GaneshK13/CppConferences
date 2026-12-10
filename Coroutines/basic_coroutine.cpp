
// C++20

#include <iostream>
#include <coroutine>

struct Task
{
	struct promise_type																						// Internally CoroutineFrame allocates promise_type on heap
	{
		Task get_return_object() { return Task(std::coroutine_handle<promise_type>::from_promise(*this)); }
		
		auto initial_suspend() { return std::suspend_never{}; }
		auto final_suspend() noexcept { return std::suspend_always{}; }
		
		void unhandled_exception() { std::abort(); }
		
		//void return_void() { return; }
		void return_value(int value) { m_nValue = value; }
		
		int m_nValue;
	}
	
	std::coroutine_handle<promise_type> handle;
	
	int get_return_value() { return handle.promise().m_nValue; }
	
	auto operator=(Task&& t) = delete;
	
	~Task()
	{
		if (handle)
			handle.destroy();
	}
};

Task f()	// Any function having "co_" like co_yield, co_return, co_await are coroutine functions()
{
	co_return 42;
}

int main()
{
	auto task = f();
	std::cout << task.get_return_value();
}

/*

EXECUTION::
-----------

	\ int main()
	
		\ Task::promise_type::get_return_object()
		/ Task::promise_type::get_return_object()
		
		\ Task::promise_type::initial_suspend()
		/ Task::promise_type::initial_suspend()
		
		\ f()
			\ Task::promise_type::return_value(int)
			/ Task::promise_type::return_value(int)
		/ f()
		
		\ Task::promise_type::final_suspend()
		/ Task::promise_type::final_suspend()
		
		42
		
	/ int main()
	
-----------

Internally struct CoroutineFrame wraps the promise_type which has the initial_block() [the coroutine_function implementation] and Task allocates the CoroutineFrame on heap

promise_type must live as long as the CoroutineFrame.
-----------
*/