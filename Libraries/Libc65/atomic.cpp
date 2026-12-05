//<atomic>'s functions that aren't templates: atomic_flag's free functions and the fences.  The rest of <atomic> is
//its templates and the assembly routines they call (atomic.asm, atomicW65C816.asm).  [atomics.flag], [atomics.fences]
#include <atomic>


namespace std
{
	bool atomic_flag_test_and_set(volatile atomic_flag* p) noexcept { return p->test_and_set(); }
	bool atomic_flag_test_and_set(atomic_flag* p) noexcept { return p->test_and_set(); }
	bool atomic_flag_test_and_set_explicit(volatile atomic_flag* p, memory_order e) noexcept { return p->test_and_set(e); }
	bool atomic_flag_test_and_set_explicit(atomic_flag* p, memory_order e) noexcept { return p->test_and_set(e); }
	void atomic_flag_clear(volatile atomic_flag* p) noexcept { p->clear(); }
	void atomic_flag_clear(atomic_flag* p) noexcept { p->clear(); }
	void atomic_flag_clear_explicit(volatile atomic_flag* p, memory_order e) noexcept { p->clear(e); }
	void atomic_flag_clear_explicit(atomic_flag* p, memory_order e) noexcept { p->clear(e); }


	//One processor: every order is kept by the call itself, as the compiler moves no memory access past one.
	extern "C" void atomic_thread_fence(memory_order e) noexcept {}
	extern "C" void atomic_signal_fence(memory_order e) noexcept {}
}
