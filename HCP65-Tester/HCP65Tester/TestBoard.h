#ifndef __TEST_BOARD_H__
#define __TEST_BOARD_H__
#include "BoardPins.h"
#include "UART.h"
#include "CommonBoard.h"


void SetupTestBoard(CBoardPins* pcBoard, size uiNumPins);
bool CheckTestBoard(CBoardPins* pcBoard);
bool TestTestBoard(CUART* pcUART, CBoardPins* pcBoard);


#endif // __TEST_BOARD_H__

