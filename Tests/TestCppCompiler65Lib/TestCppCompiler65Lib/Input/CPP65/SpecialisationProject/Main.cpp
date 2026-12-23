#include "Specialised.h"


//Each explicit specialisation is Specialised.cpp's, where the template's would give 1.
int main()
{
	SHolder<int>	sInt(5);
	SHolder<char>	sChar(6);
	SHolder<long>	sLong(7);
	SPlain			sPlain;
	int				iResult;

	iResult = 0;
	iResult += (Kind('a') == 20) * 1;
	iResult += (Kind(4L) == 30) * 2;
	iResult += (Kind(4) == 1) * 4;
	iResult += (sInt.Get() == 45) * 8;
	iResult += (sChar.mValue == 9) * 16;
	iResult += (sInt.Add('b') == 60) * 32;
	iResult += (sInt.Add(1) == 1) * 64;
	iResult += (SHolder<long>::siMade == 101) * 128;
	iResult += (sPlain.Twice(8) == 16) * 256;
	iResult += (sPlain.Twice(8L) == 1) * 512;
	return iResult;
}

