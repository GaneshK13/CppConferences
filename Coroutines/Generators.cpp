/*
	C++23: Generators
*/

#include <iostream>
#include <coroutine>
#include <generator>

std::generator<int> f()	// Any function having "co_" like co_yield, co_return, co_await are coroutine functions()
{
	co_yield 1;
	co_yield 1;
}

int main()
{
	for (int i : f())
	{
		std::cout << task.get_yielded_value();
	}
}

/*

EXECUTION::
-----------

	\ int main()
	
		\ std::generator<int> f()
			1
			1
		/ std::generator<int> f()
		
	/ int main()
	
-----------

Internally struct CoroutineFrame wraps the promise_type which has the initial_block() [the coroutine_function implementation] and Task allocates the CoroutineFrame on heap

promise_type must live as long as the CoroutineFrame.
-----------
*/