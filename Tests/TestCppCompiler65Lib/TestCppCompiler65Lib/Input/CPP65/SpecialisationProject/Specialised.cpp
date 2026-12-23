#include "Specialised.h"


//Nothing in this unit calls these: Main.cpp does.
template<>
int Kind<char>(char c)
{
	return 20;
}


template<>
int Kind(long l)
{
	return 30;
}


template<>
int SHolder<int>::Get(void)
{
	return mValue * 9;
}


template<>
SHolder<char>::SHolder(char value)
{
	mValue = (char)(value + 3);
}


template<>
template<>
int SHolder<int>::Add(char c)
{
	return 60;
}


template<>
int SHolder<long>::siMade = 100;


template<>
int SPlain::Twice(int i)
{
	return i * 2;
}

