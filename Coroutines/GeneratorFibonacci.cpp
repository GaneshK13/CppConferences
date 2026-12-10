/*
	Generator Fibonacci
*/

#include <iostream>
#include <coroutine>
#include <generator>

std::generator<int> f()	// Any function having "co_" like co_yield, co_return, co_await are coroutine functions()
{
	int a = 0, b = 1;
	co_yield a;
	while (true)
	{
		co_yield a = std::exchange(b, a + b);
	}
}

int main()
{
	for (int i : f() | std::views::take(10))
	{
		std::cout << task.get_yielded_value();
	}
}