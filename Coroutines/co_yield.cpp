/*
	co_yield: suspension point which is resumable and we can get values out just like co_return
*/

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
		//void return_value(int value) { m_nReturnValue = value; }
		auto yield_value(int value) { m_nYieldValue = value; return std::suspend_always{}; }
		
		int m_nReturnValue;
		int m_nYieldValue;
	}
	
	std::coroutine_handle<promise_type> handle;
	
	int get_returned_value() { return handle.promise().m_nReturnValue; }
	int get_yielded_value() { return handle.promise().m_nYieldValue; }
	
	//void resume() { handle.resume(); }
	bool resume() { handle.resume(); return handle.done(); }
	
	auto operator=(Task&& t) = delete;
	
	~Task()
	{
		if (handle)
			handle.destroy();
	}
};

Task f()	// Any function having "co_" like co_yield, co_return, co_await are coroutine functions()
{
	co_yield 1;
	co_yield 1;
	
	co_return 42;
}

int main()
{
	auto task = f();
	
	//task.resume();
	while (!task.resume())
	{
		std::cout << task.get_yielded_value();
	}
	
	std::cout << task.get_returned_value();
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
			\ Task::promise_type::yield_value(int)
			/ Task::promise_type::yield_value(int)
			
			1
			
			\ Task::promise_type::return_value(int)
			/ Task::promise_type::return_value(int)
			
		/ f()
		
		\ Task::promise_type::final_suspend()
		/ Task::promise_type::final_suspend()
		
		42
		
	/ int main()
	
*/