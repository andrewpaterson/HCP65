//<type_traits>: each group of traits, a bit each.  [meta]
#include <type_traits>
#include <stddef.h>
struct SPlain { int i; };
struct SMade { int i; SMade() : i(1) {} SMade(int j) : i(j) {} };
struct SBase { virtual ~SBase() {} };
struct SDerived final : SBase {};
struct SAbstract { virtual void f() = 0; };
struct SEmpty {};
struct SThrows { SThrows() noexcept(false) {} SThrows(const SThrows&) noexcept(false) {} SThrows& operator=(const SThrows&) noexcept(false) { return *this; } };
struct SNoDestructor { ~SNoDestructor() = delete; };
union UValue { int i; float f; };
enum EColour { EC_Red };
enum class EByte : unsigned char { B_One };
int Function(int);
struct SCall { long operator()(int) { return 0; } };
struct SMember { int i; char Get(int); };
static_assert(std::is_same<std::remove_cv<const volatile int>::type, int>::value && std::integral_constant<int, 3>() == 3, "constant");
int main()
{
	using namespace std;
	int	r = 0;

	r += (integral_constant<int, 5>::value == 5 && true_type::value && !false_type() && is_same<true_type::value_type, bool>::value);
	r += (is_void<const void>::value && !is_void<int>::value && is_null_pointer<decltype(nullptr)>::value && is_integral<const char16_t>::value && is_integral<bool>::value && !is_integral<float>::value && is_floating_point<volatile long double>::value) * 2;
	r += (is_array<int[]>::value && is_array<int[3]>::value && !is_array<int*>::value && is_pointer<int* const>::value && !is_pointer<int>::value && is_lvalue_reference<int&>::value && is_rvalue_reference<int&&>::value && !is_reference<int>::value) * 4;
	r += (is_function<int(int)>::value && is_function<decltype(Function)>::value && !is_function<int(*)(int)>::value && !is_function<int&>::value && is_member_function_pointer<void (SBase::*)()>::value && is_member_object_pointer<int SPlain::*>::value && !is_member_object_pointer<void (SBase::*)()>::value) * 8;
	r += (is_enum<EColour>::value && is_enum<EByte>::value && is_union<UValue>::value && !is_union<SPlain>::value && is_class<SPlain>::value && !is_class<UValue>::value && !is_class<int>::value) * 16;
	r += (is_arithmetic<int>::value && is_fundamental<void>::value && is_object<SPlain>::value && !is_object<int&>::value && is_scalar<EColour>::value && is_scalar<int SPlain::*>::value && is_compound<SPlain>::value && is_member_pointer<int SPlain::*>::value) * 32;
	r += (is_const<const int>::value && !is_const<const int*>::value && is_volatile<volatile int>::value && is_signed<int>::value && is_unsigned<unsigned char>::value && !is_signed<SPlain>::value && is_signed<float>::value && is_unsigned<bool>::value) * 64;
	r += (is_trivial<SPlain>::value && !is_trivial<SMade>::value && is_pod<SPlain>::value && is_standard_layout<SPlain>::value && is_empty<SEmpty>::value && is_polymorphic<SBase>::value && is_abstract<SAbstract>::value && is_final<SDerived>::value && is_literal_type<SPlain>::value && is_trivially_copyable<SMade>::value) * 128;
	r += (is_constructible<SMade, int>::value && !is_constructible<SMade, int*>::value && is_default_constructible<SPlain>::value && is_copy_constructible<SMade>::value && is_move_constructible<SMade>::value && is_assignable<int&, int>::value && !is_assignable<int, int>::value && is_copy_assignable<SPlain>::value && is_move_assignable<SPlain>::value) * 256;
	r += (is_destructible<SPlain>::value && is_destructible<int>::value && is_destructible<int&>::value && !is_destructible<void>::value && !is_destructible<SNoDestructor>::value && is_destructible<int[2]>::value && !is_destructible<int[]>::value && has_virtual_destructor<SDerived>::value && !has_virtual_destructor<SPlain>::value) * 512;
	r += (is_trivially_default_constructible<SPlain>::value && !is_trivially_default_constructible<SMade>::value && is_trivially_copy_constructible<SMade>::value && is_trivially_move_constructible<int>::value && is_trivially_copy_assignable<SPlain>::value && is_trivially_move_assignable<SPlain>::value && is_trivially_destructible<SPlain>::value && !is_trivially_destructible<SBase>::value) * 1024;
	r += (is_nothrow_default_constructible<SPlain>::value && !is_nothrow_default_constructible<SThrows>::value && is_nothrow_copy_constructible<int>::value && !is_nothrow_copy_constructible<SThrows>::value && !is_nothrow_copy_assignable<SThrows>::value && is_nothrow_move_assignable<SPlain>::value && is_nothrow_destructible<SPlain>::value && !is_nothrow_constructible<SMade, int*>::value) * 2048;
	r += (rank<int[2][3]>::value == 2 && extent<int[2][3], 1>::value == 3 && extent<int[]>::value == 0 && alignment_of<char>::value == 1 && is_base_of<SBase, SDerived>::value && !is_base_of<SDerived, SBase>::value && is_convertible<SDerived*, SBase*>::value && !is_convertible<SBase*, SDerived*>::value && is_convertible<void, void>::value && !is_convertible<int, void>::value) * 4096;
	r += (is_same<remove_reference<int&&>::type, int>::value && is_same<add_lvalue_reference<void>::type, void>::value && is_same<add_lvalue_reference<int>::type, int&>::value && is_same<add_rvalue_reference<int>::type, int&&>::value && is_same<add_rvalue_reference<int&>::type, int&>::value && is_same<remove_pointer<int* const>::type, int>::value && is_same<add_pointer<int&>::type, int*>::value && is_same<remove_all_extents<int[2][3]>::type, int>::value && is_same<remove_extent<int[2][3]>::type, int[3]>::value && is_same<add_cv_t<int>, const volatile int>::value) * 8192;
	r += (is_same<make_signed<unsigned short>::type, short>::value && is_same<make_unsigned<const int>::type, const unsigned int>::value && is_same<make_unsigned<char>::type, unsigned char>::value && sizeof(make_signed<EColour>::type) == sizeof(EColour) && is_signed<make_signed<char32_t>::type>::value && is_same<decay<const int[3]>::type, const int*>::value && is_same<decay<int(int)>::type, int(*)(int)>::value && is_same<decay<const SPlain&>::type, SPlain>::value
		&& is_same<common_type<char, short, int>::type, int>::value && is_same<common_type<SDerived*, SBase*>::type, SBase*>::value && is_same<underlying_type<EByte>::type, unsigned char>::value && is_same<enable_if_t<true, int>, int>::value && is_same<conditional_t<false, int, char>, char>::value && is_same<result_of<SCall(int)>::type, long>::value && is_same<result_of_t<int (*(char))(int)>, int>::value && is_same<result_of<char (SMember::*(SMember*, int))(int)>::type, char>::value && is_same<result_of<char (SMember::*(SMember&, short))(int)>::type, char>::value && is_same<result_of<int SMember::*(SMember&)>::type, int&>::value
		&& sizeof(aligned_storage<7>::type) >= 7 && sizeof(aligned_union<1, int, double>::type) >= sizeof(double) && aligned_union<1, int, char>::alignment_value == alignof(int)) * 16384;
	return r;
}
