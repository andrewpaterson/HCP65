//<atomic>: each size's load, store, exchange and compare and exchange, an integer's fetch operations and operators, a
//pointer's arithmetic, atomic_flag, the free functions and the macros.  [atomics]
#include <atomic>
#include <stdint.h>
struct SPair { short a; short b; };
std::atomic<long long>	gllTotal(5);
std::atomic_flag		gcFlag = ATOMIC_FLAG_INIT;
int main()
{
	using namespace std;
	atomic<char>			c(10);
	atomic<short>			s(1000);
	atomic<long>			l(100000L);
	atomic<unsigned long long>	ull(0x123456789ULL);
	atomic<bool>			b(false);
	atomic<SPair>			p;
	atomic<int*>			pi;
	int						ai[4] = { 1, 2, 3, 4 };
	SPair					sPair = { 3, 4 };
	SPair					sOther = { 7, 8 };
	char					cExpected;
	long					lExpected;
	unsigned long long		ullExpected;
	int*					piExpected;
	int						r = 0;

	r += (c.load() == 10 && c.exchange(20) == 10 && c == 20 && c.fetch_add(5) == 20 && c.fetch_sub(1) == 25 && (c |= 0x40) == 0x58 && (c &= 0x0F) == 8 && (c ^= 3) == 11 && ++c == 12 && c-- == 12 && c == 11);
	cExpected = 9;
	r += (!c.compare_exchange_strong(cExpected, 1) && cExpected == 11 && c.compare_exchange_weak(cExpected, 1) && c == 1) * 2;
	r += (s.fetch_add(234) == 1000 && s.fetch_sub(34) == 1234 && s.fetch_and(0x3FF) == 1200 && s.fetch_or(0x4000) == 176 && s.fetch_xor(0x4001) == 0x40B0 && s.load() == 0xB1 && (s = 7) == 7 && s == 7) * 4;
	lExpected = 100000L;
	r += (l.fetch_add(70000L) == 100000L && l.compare_exchange_strong(lExpected, 1L) == false && lExpected == 170000L && l.compare_exchange_strong(lExpected, -1L) && l.load() == -1L && l.fetch_and(0xFF00FFL) == -1L && l == 0xFF00FFL && l.fetch_or(0x100L) == 0xFF00FFL && l.fetch_xor(0xFF0000L) == 0xFF01FFL && l.fetch_sub(0x1FFL) == 0x1FFL && l == 0L) * 8;
	ullExpected = 0x123456789ULL;
	r += (ull.fetch_add(0xFFFFFFFFULL) == 0x123456789ULL && ull == 0x223456788ULL && ull.exchange(1ULL << 40) == 0x223456788ULL && ull.fetch_sub(1) == (1ULL << 40) && ull == 0xFFFFFFFFFFULL && !ull.compare_exchange_strong(ullExpected, 0) && ullExpected == 0xFFFFFFFFFFULL && ull.compare_exchange_strong(ullExpected, 0x8000000000000001ULL) && ull.fetch_xor(1) == 0x8000000000000001ULL && ull.load() == 0x8000000000000000ULL) * 16;
	b.store(true);
	r += (b.load() && b.exchange(false) && !b && atomic_is_lock_free(&b) && b.is_lock_free()) * 32;
	p.store(sPair);
	r += (p.load().a == 3 && p.exchange(sOther).b == 4 && p.load().a == 7 && p.compare_exchange_strong(sOther, sPair) && p.load().b == 4 && !p.compare_exchange_strong(sOther, sPair) && sOther.a == 3) * 64;
	pi = ai;
	piExpected = ai + 1;
	r += (pi.fetch_add(2) == ai && pi == ai + 2 && ++pi == ai + 3 && (pi -= 2) == ai + 1 && pi-- == ai + 1 && *pi.load() == 1 && pi.compare_exchange_strong(piExpected, ai + 3) == false && piExpected == ai && pi.compare_exchange_strong(piExpected, ai + 3) && *pi == 4) * 128;
	r += (!gcFlag.test_and_set() && gcFlag.test_and_set() && atomic_flag_test_and_set(&gcFlag) && (atomic_flag_clear(&gcFlag), !gcFlag.test_and_set(memory_order_acquire)) && (gcFlag.clear(memory_order_release), !atomic_flag_test_and_set_explicit(&gcFlag, memory_order_relaxed))) * 256;
	r += (atomic_load(&gllTotal) == 5 && atomic_fetch_add(&gllTotal, 10LL) == 5 && atomic_exchange_explicit(&gllTotal, -2LL, memory_order_acq_rel) == 15 && gllTotal.load(memory_order_relaxed) == -2) * 512;
	atomic_store(&l, 9L);
	lExpected = 9;
	r += (atomic_compare_exchange_weak(&l, &lExpected, 10L) && atomic_load_explicit(&l, memory_order_consume) == 10 && kill_dependency(l.load()) == 10 && atomic_fetch_xor(&l, 3L) == 10 && atomic_fetch_and_explicit(&l, 1L, memory_order_seq_cst) == 9 && atomic_fetch_add(&pi, 0) == ai + 3) * 1024;
	atomic_thread_fence(memory_order_seq_cst);
	atomic_signal_fence(memory_order_seq_cst);
	r += (ATOMIC_INT_LOCK_FREE == 2 && ATOMIC_LLONG_LOCK_FREE == 2 && ATOMIC_POINTER_LOCK_FREE == 2 && memory_order_relaxed != memory_order_seq_cst && sizeof(atomic_int) == sizeof(int) && sizeof(atomic_llong) == sizeof(long long)) * 2048;
	return r;
}
