#ifndef __HCP65_UART_PRINTER_H__
#define __HCP65_UART_PRINTER_H__
#include <stdio.h>
#include "BaseLib/Chars.h"
#include "BaseLib/Mutex.h"
#include "HCP65UART.h"


#define HCP65_UART_PRINTER_LINE		256		//A line longer than this is printed in pieces.


//The far end of a UART's line as a file the host writes (Attach; the emulator's is its standard output): what the
//HCP65 sends is printed a line at a time, with each line's CR dropped, so a program's console output reaches what
//ran the emulator (the IDE's Run tab, HCP65-IDE's TestBaseLibOnHCP65Plan.txt T3).  Attached, the far end's RTS and
//DTR are on (the UART's CTS, DSR and DCD), so the HCP65 can send.  Received is on the HCP65's thread; each line is
//flushed as it ends, and what is left of one when it is detached.
class CHCP65UARTPrinter : public CHCP65UARTHost
{
protected:
	CHCP65UART*		mpcUART;
	FILE*			mpfFile;
	CMutex			mcMutex;
	CChars			mszLine;		//Under mcMutex.

public:
	void		Init(FILE* pfFile);
	void		Kill(void);

	void		Attach(CHCP65UART* pcUART);
	void		Detach(void);
	void		Forget(void);
	CHCP65UART*	GetUART(void) const;

	void		Received(CHCP65UART* pcUART, uint8 uiCharacter) override;
	void		Flush(void);
};


#endif // __HCP65_UART_PRINTER_H__
