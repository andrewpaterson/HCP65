#ifndef __BOARD_SPIN_H__
#define __BOARD_SPIN_H__
#include "BaseLib/PrimitiveTypes.h"


#define BOARD_SPIN_TURN_MS			30000	//How long a turn takes left to itself.
#define BOARD_SPIN_FASTEST_TURN_MS	400		//A turn at the fastest it can be flicked.
#define BOARD_SPIN_SLOW_MS			1000	//How long what a flick added takes to fall to about a third (1/e).
#define BOARD_SPIN_FLICK_MS			80		//What it turned in this long before it's let go is how fast it was flicked.
#define BOARD_SPIN_FLICK_LEAST_MS	20		//But a press shorter than this is taken to have lasted this long.
#define BOARD_SPIN_RADIUS			300.0f	//Pixels from the middle of the picture to the edge the pointer is taken to hold.
#define BOARD_SPIN_MOVES			16		//The last moves remembered: more than come in BOARD_SPIN_FLICK_MS.


//A move of the pointer while it held the board.
struct SBoardSpinMove
{
	int64		iTime;
	float32		fTurn;	//Radians.
};


//How the Board Configuration picture turns.  Left alone it goes round slowly, once in BOARD_SPIN_TURN_MS.  Held
//(Hold, with the pointer's x) it stops and turns only with the pointer (Drag), its near edge staying under it.  Let go
//(Release) it keeps the speed it was being dragged at, which is none if the pointer was still, and Advance brings that
//back to the slow turn.
//
//Times are milliseconds on the clock GetDebugTickCount has; angles are radians, the camera's yaw.
class CBoardSpin
{
protected:
	float32			mfYaw;
	float32			mfSpeed;	//Radians a millisecond while it isn't held.
	bool			mbHeld;
	int32			miX;		//The pointer's when it was last heard of.
	int64			miHeldTime;
	int64			miTime;		//Turned as far as it would be by then, -1 before the first Advance.
	SBoardSpinMove	masMoves[BOARD_SPIN_MOVES];
	size			muiMoves;	//Since it was held; the last BOARD_SPIN_MOVES of them are remembered.

public:
	void		Init(void);

	void		Hold(int32 iX, int64 iTime);
	void		Drag(int32 iX, int64 iTime);
	void		Release(int64 iTime);
	float32		Advance(int64 iTime);
	bool		IsHeld(void) const;
	bool		IsFast(void) const;
};


#endif // __BOARD_SPIN_H__
