#include "HCP65UARTPrinter.h"


//////////////////////////////////////////////////////////////////////////
//
// Not attached; lines go to pfFile.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65UARTPrinter::Init(FILE* pfFile)
{
	mpcUART = NULL;
	mpfFile = pfFile;
	mcMutex.Init();
	mszLine.Init();
}


//////////////////////////////////////////////////////////////////////////
//
//
//////////////////////////////////////////////////////////////////////////
void CHCP65UARTPrinter::Kill(void)
{
	Detach();
	mszLine.Kill();
	mcMutex.Kill();
}


//////////////////////////////////////////////////////////////////////////
//
// At the far end of pcUART's line (out of any other), with the far end's
// RTS and DTR on.
//
//////////////////////////////////////////////////////////////////////////
//noinspection DuplicatedCode: CHCP65Terminal's: each host keeps its own UART, which CHCP65UARTHost doesn't.
void CHCP65UARTPrinter::Attach(CHCP65UART* pcUART)
{
	Detach();
	mpcUART = pcUART;
	mpcUART->SetHost(this);
	mpcUART->HostSetCTS(true);
	mpcUART->HostSetDSR(true);
	mpcUART->HostSetDCD(true);
}


//////////////////////////////////////////////////////////////////////////
//
// What is left of the line is printed.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65UARTPrinter::Detach(void)
{
	if (mpcUART && (mpcUART->GetHost() == this))
	{
		mpcUART->SetHost(NULL);
	}
	mpcUART = NULL;
	Flush();
}


//////////////////////////////////////////////////////////////////////////
//
// Not attached, without touching the UART it was at: its board has gone
// (the machine's boards changed).  What is left of the line is printed.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65UARTPrinter::Forget(void)
{
	mpcUART = NULL;
	Flush();
}


CHCP65UART* CHCP65UARTPrinter::GetUART(void) const { return mpcUART; }


//////////////////////////////////////////////////////////////////////////
//
// On the HCP65's thread: a CR is dropped, a LF ends the line, which is
// printed then, as a full one is.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65UARTPrinter::Received(CHCP65UART* pcUART, uint8 uiCharacter)
{
	bool	bPrint;

	if (uiCharacter == '\r')
	{
		return;
	}
	mcMutex.Lock();
	mszLine.Append((char)uiCharacter);
	bPrint = (uiCharacter == '\n') || (mszLine.Length() >= HCP65_UART_PRINTER_LINE);
	mcMutex.Unlock();
	if (bPrint)
	{
		Flush();
	}
}


//////////////////////////////////////////////////////////////////////////
//
// The line so far, printed and flushed.
//
//////////////////////////////////////////////////////////////////////////
void CHCP65UARTPrinter::Flush(void)
{
	mcMutex.Lock();
	if ((mpfFile != NULL) && (mszLine.Length() > 0))
	{
		fwrite(mszLine.Text(), 1, mszLine.Length(), mpfFile);
		fflush(mpfFile);
	}
	mszLine.Clear();
	mcMutex.Unlock();
}
