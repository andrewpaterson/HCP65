//Included twice by each unit: #pragma once is each unit's own, so every unit (preprocessed at the same time as
//others) still declares these.
#pragma once


int Twice(int x);
int Outer(int x);
int UseOuter(int x);


//A member template given its default argument in its class and defined outside it: the definition has the default
//from then on, which a unit compiled again mustn't take for one written on the definition.
class CScale
{
public:
	template<class T> T Scale(T x, T uiBy = 3);
};


template<class T> T CScale::Scale(T x, T uiBy)
{
	return x * uiBy;
}
