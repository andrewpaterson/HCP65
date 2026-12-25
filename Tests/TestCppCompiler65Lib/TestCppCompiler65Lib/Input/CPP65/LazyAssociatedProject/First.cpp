#include "Shape.h"


int FirstValue(void)
{
	Draw::CShape	c;

	c.Init(2, 3);
	return Draw::Area(c) + Draw::Twice(c);
}

