#ifndef __SPECIALISED_H__
#define __SPECIALISED_H__


//Templates whose explicit specialisations are only declared here: Specialised.cpp defines them.
template<class T>
int Kind(T t)
{
	return 1;
}


template<> int Kind<char>(char c);
template<> int Kind(long l);
template<> int Kind(short s);


template<class T>
struct SHolder
{
	T			mValue;
	static int	siMade;

	SHolder(T value) { mValue = value; siMade++; }

	int Get(void) { return 1; }

	template<class U>
	int Add(U u) { return 1; }
};


template<class T>
int SHolder<T>::siMade = 0;


template<> int SHolder<int>::Get(void);
template<> SHolder<char>::SHolder(char value);
template<> template<> int SHolder<int>::Add(char c);
template<> int SHolder<long>::siMade;


struct SPlain
{
	template<class T>
	int Twice(T t) { return 1; }
};


template<> int SPlain::Twice(int i);


#endif // __SPECIALISED_H__
