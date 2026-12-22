//Generated twice from one syntax tree (TestCPP65Jobs.cpp's TestCPP65JobsAgainDefaultArguments).
struct S
{
	int v;

	template<class T> T Add(T t, int* p = 0);
	template<class T> int Size(T t = T());
};


template<class U>
U S::Add(U u, int* p)
{
	return u + v + (p ? *p : 0);
}


template<class U>
int S::Size(U u)
{
	return (int)sizeof(U) + (int)u;
}


template<class T> T Scale(T t, int n = 4);


int Before(int i)
{
	return Scale(i);
}


template<class U>
U Scale(U u, int n)
{
	return u * n;
}


int main()
{
	S	s = { 3 };
	int	i = 5;

	return s.Add(2) + s.Add(1, &i) + s.Size<char>() + Before(10) + Scale(6, 10);
}
