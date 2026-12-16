#include <math.h>
#include "BoardSpin.h"


#define BOARD_SPIN_WHOLE_TURN	6.28318530718f
#define BOARD_SPIN_SLOW			(BOARD_SPIN_WHOLE_TURN / BOARD_SPIN_TURN_MS)
#define BOARD_SPIN_FASTEST		(BOARD_SPIN_WHOLE_TURN / BOARD_SPIN_FASTEST_TURN_MS)


//////////////////////////////////////////////////////////////////////////
//
// Turning slowly.
//
//////////////////////////////////////////////////////////////////////////
void CBoardSpin::Init(void)
{
	mfYaw = 0.0f;
	mfSpeed = BOARD_SPIN_SLOW;
	mbHeld = false;
	miX = 0;
	miHeldTime = 0;
	miTime = -1;
	muiMoves = 0;
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer has hold of it at iX: it stops where it is.
//
//////////////////////////////////////////////////////////////////////////
void CBoardSpin::Hold(int32 iX, int64 iTime)
{
	Advance(iTime);
	mbHeld = true;
	miX = iX;
	miHeldTime = iTime;
	muiMoves = 0;
	mfSpeed = 0.0f;
}


//////////////////////////////////////////////////////////////////////////
//
// The pointer that holds it has moved to iX.
//
//////////////////////////////////////////////////////////////////////////
void CBoardSpin::Drag(int32 iX, int64 iTime)
{
	SBoardSpinMove*	psMove;

	if (!mbHeld || (iX == miX))
	{
		return;
	}
	psMove = &masMoves[muiMoves % BOARD_SPIN_MOVES];
	psMove->iTime = iTime;
	psMove->fTurn = (float32)(iX - miX) / BOARD_SPIN_RADIUS;
	muiMoves++;
	mfYaw += psMove->fTurn;
	miX = iX;
}


//////////////////////////////////////////////////////////////////////////
//
// Let go, at the speed it was turned in the last BOARD_SPIN_FLICK_MS (or
// since it was held, if that's less).
//
//////////////////////////////////////////////////////////////////////////
void CBoardSpin::Release(int64 iTime)
{
	float32	fTurn;
	int64	iLasted;
	size	i;

	if (!mbHeld)
	{
		return;
	}
	fTurn = 0.0f;
	for (i = 0; (i < muiMoves) && (i < BOARD_SPIN_MOVES); i++)
	{
		if (iTime - masMoves[i].iTime <= BOARD_SPIN_FLICK_MS)
		{
			fTurn += masMoves[i].fTurn;
		}
	}
	iLasted = iTime - miHeldTime;
	iLasted = (iLasted < BOARD_SPIN_FLICK_LEAST_MS) ? BOARD_SPIN_FLICK_LEAST_MS : iLasted;
	iLasted = (iLasted > BOARD_SPIN_FLICK_MS) ? BOARD_SPIN_FLICK_MS : iLasted;
	mfSpeed = fTurn / (float32)iLasted;
	mfSpeed = fmaxf(-BOARD_SPIN_FASTEST, fminf(BOARD_SPIN_FASTEST, mfSpeed));
	mbHeld = false;
	miTime = iTime;
}


//////////////////////////////////////////////////////////////////////////
//
// Turns it on to iTime and returns its yaw.  What its speed is over the
// slow turn's falls away as a spinning top's does, quickly then slowly;
// the turn is that added up, so it's the same however often this is called.
//
//////////////////////////////////////////////////////////////////////////
float32 CBoardSpin::Advance(int64 iTime)
{
	float32	fPassed;
	float32	fLeft;

	if (!mbHeld && (miTime >= 0) && (iTime > miTime))
	{
		fPassed = (float32)(iTime - miTime);
		fLeft = expf(-fPassed / BOARD_SPIN_SLOW_MS);
		mfYaw += BOARD_SPIN_SLOW * fPassed + (mfSpeed - BOARD_SPIN_SLOW) * BOARD_SPIN_SLOW_MS * (1.0f - fLeft);
		mfSpeed = BOARD_SPIN_SLOW + (mfSpeed - BOARD_SPIN_SLOW) * fLeft;
	}
	if (iTime > miTime)
	{
		miTime = iTime;
	}
	mfYaw = fmodf(mfYaw, BOARD_SPIN_WHOLE_TURN);
	return mfYaw;
}


bool CBoardSpin::IsHeld(void) const { return mbHeld; }
bool CBoardSpin::IsFast(void) const { return fabsf(mfSpeed) > BOARD_SPIN_SLOW * 1.5f; }  //Fast enough to want more pictures than the slow turn.
