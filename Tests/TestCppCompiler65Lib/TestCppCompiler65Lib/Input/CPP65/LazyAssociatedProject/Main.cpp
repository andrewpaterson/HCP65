#include "Shape.h"


int FirstValue(void);


//Another Area, which takes a shape too, but not as well as the shapes' own, which only the argument leads to.
class CAny
{
public:
	int		miArea;

	CAny(const Draw::CShape& c) : miArea(90) {}
};


int Area(CAny c)
{
	return c.miArea;
}


int main()
{
	Draw::CShape	c;

	c.Init(4, 5);
	return FirstValue() + Area(c) * 100 + Twice(c) * 10000;
}

