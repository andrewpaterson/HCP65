#ifndef __SHAPE_H__
#define __SHAPE_H__


namespace Draw
{


class CShape
{
public:
	int		miWidth;
	int		miHeight;

	void	Init(int iWidth, int iHeight) { miWidth = iWidth; miHeight = iHeight; }
};


inline int Area(const CShape& c) { return c.miWidth * c.miHeight; }


template<class T> int Twice(const T& t) { return Area(t) * 2; }


}


#endif // __SHAPE_H__

