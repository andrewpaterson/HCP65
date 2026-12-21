; Libc65's atomic operations for the 65C64, which <atomic> calls (CommonLibraries Cpp14CompliancePlan.txt D1 n): load,
; store, exchange, compare and exchange, and fetch and add, subtract, and, or and xor of 32 and 64 bit objects, and
; all but load and store of 8 and 16 bit ones (<atomic> loads and stores those as they are).  An interrupt handler sees each done or not started: each holds the interrupts off (sep (e, l)) only
; while it reads and writes the object, and pul P puts e and l back as they were.  A load or a store is one
; instruction, which an interrupt can't come into, so they leave the interrupts as they are.
;
; Each takes a pointer to its arguments (<atomic>'s __SAtomicArguments), in A at its register entry (name.a) and on
; the stack at its plain one:
;	+0	the object
;	+4	the expected value: compare and exchange stores the value only if the object holds it, else writes the
;		object's value here
;	+8	the value to store, exchange or apply
;	+12	where the object's value before goes (load, exchange and the fetch operations)
; Compare and exchange returns 1 in A if it stored, else 0.  A, B, X, Y and the flags change, V and S are kept, and
; A, B, X and Y are 32 bits wide on the way out (pul P puts the widths back).

		.section text.Atomic
		.global ___AtomicLoad32, ___AtomicLoad32.a, ___AtomicStore32, ___AtomicStore32.a, ___AtomicExchange32, ___AtomicExchange32.a, ___AtomicCompareExchange32, ___AtomicCompareExchange32.a
		.global ___AtomicFetchAdd32, ___AtomicFetchAdd32.a, ___AtomicFetchSub32, ___AtomicFetchSub32.a, ___AtomicFetchAnd32, ___AtomicFetchAnd32.a, ___AtomicFetchOr32, ___AtomicFetchOr32.a
		.global ___AtomicFetchXor32, ___AtomicFetchXor32.a, ___AtomicLoad64, ___AtomicLoad64.a, ___AtomicStore64, ___AtomicStore64.a, ___AtomicExchange64, ___AtomicExchange64.a
		.global ___AtomicCompareExchange64, ___AtomicCompareExchange64.a, ___AtomicFetchAdd64, ___AtomicFetchAdd64.a, ___AtomicFetchSub64, ___AtomicFetchSub64.a, ___AtomicFetchAnd64, ___AtomicFetchAnd64.a
		.global ___AtomicFetchOr64, ___AtomicFetchOr64.a, ___AtomicFetchXor64, ___AtomicFetchXor64.a, ___AtomicCompareExchange8, ___AtomicCompareExchange8.a, ___AtomicCompareExchange16, ___AtomicCompareExchange16.a
		.global ___AtomicExchange8, ___AtomicExchange8.a, ___AtomicFetchAdd8, ___AtomicFetchAdd8.a, ___AtomicFetchSub8, ___AtomicFetchSub8.a, ___AtomicFetchAnd8, ___AtomicFetchAnd8.a, ___AtomicFetchOr8, ___AtomicFetchOr8.a, ___AtomicFetchXor8, ___AtomicFetchXor8.a
		.global ___AtomicExchange16, ___AtomicExchange16.a, ___AtomicFetchAdd16, ___AtomicFetchAdd16.a, ___AtomicFetchSub16, ___AtomicFetchSub16.a, ___AtomicFetchAnd16, ___AtomicFetchAnd16.a, ___AtomicFetchOr16, ___AtomicFetchOr16.a, ___AtomicFetchXor16, ___AtomicFetchXor16.a

; void __AtomicLoad32(__SAtomicArguments*): the object, to the result.
___AtomicLoad32:
		cpy A, [5 + S]
___AtomicLoad32.a:
		cpy Y, A
		cpy X, [Y]
		cpy Y, [12 + Y]
		cpy A, [X]
		cpy [Y], A
		ret

; void __AtomicStore32(__SAtomicArguments*): the value, to the object.
___AtomicStore32:
		cpy A, [5 + S]
___AtomicStore32.a:
		cpy Y, A
		cpy X, [Y]
		cpy Y, [8 + Y]
		cpy A, [Y]
		cpy [X], A
		ret

; void __AtomicExchange32(__SAtomicArguments*): the value to the object, its value before to the result.
___AtomicExchange32:
		cpy A, [5 + S]
___AtomicExchange32.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [X], B
		cpy [V], A
		pul P
		pul V
		ret

; void __AtomicFetchAdd32(__SAtomicArguments*): the object's value to the result, then the object plus the value to the object.
___AtomicFetchAdd32:
		cpy A, [5 + S]
___AtomicFetchAdd32.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		add A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicFetchSub32(__SAtomicArguments*): the object's value to the result, then the object less the value to the object.
___AtomicFetchSub32:
		cpy A, [5 + S]
___AtomicFetchSub32.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		sub A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicFetchAnd32(__SAtomicArguments*): the object's value to the result, then the object and the value to the object.
___AtomicFetchAnd32:
		cpy A, [5 + S]
___AtomicFetchAnd32.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		and A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicFetchOr32(__SAtomicArguments*): the object's value to the result, then the object or the value to the object.
___AtomicFetchOr32:
		cpy A, [5 + S]
___AtomicFetchOr32.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		or A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicFetchXor32(__SAtomicArguments*): the object's value to the result, then the object xor the value to the object.
___AtomicFetchXor32:
		cpy A, [5 + S]
___AtomicFetchXor32.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		xor A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicLoad64(__SAtomicArguments*): the object, to the result.
___AtomicLoad64:
		cpy A, [5 + S]
___AtomicLoad64.a:
		cpy Y, A
		cpy X, [Y]
		cpy Y, [12 + Y]
		psh P
		wth A, 64
		cpy A, [X]
		cpy [Y], A
		pul P
		ret

; void __AtomicStore64(__SAtomicArguments*): the value, to the object.
___AtomicStore64:
		cpy A, [5 + S]
___AtomicStore64.a:
		cpy Y, A
		cpy X, [Y]
		cpy Y, [8 + Y]
		psh P
		wth A, 64
		cpy A, [Y]
		cpy [X], A
		pul P
		ret

; void __AtomicExchange64(__SAtomicArguments*): the value to the object, its value before to the result.
___AtomicExchange64:
		cpy A, [5 + S]
___AtomicExchange64.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		wtth (A, B), 64
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [X], B
		cpy [V], A
		pul P
		pul V
		ret

; void __AtomicFetchAdd64(__SAtomicArguments*): the object's value to the result, then the object plus the value to the object.
___AtomicFetchAdd64:
		cpy A, [5 + S]
___AtomicFetchAdd64.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		wtth (A, B), 64
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		add A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicFetchSub64(__SAtomicArguments*): the object's value to the result, then the object less the value to the object.
___AtomicFetchSub64:
		cpy A, [5 + S]
___AtomicFetchSub64.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		wtth (A, B), 64
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		sub A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicFetchAnd64(__SAtomicArguments*): the object's value to the result, then the object and the value to the object.
___AtomicFetchAnd64:
		cpy A, [5 + S]
___AtomicFetchAnd64.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		wtth (A, B), 64
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		and A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicFetchOr64(__SAtomicArguments*): the object's value to the result, then the object or the value to the object.
___AtomicFetchOr64:
		cpy A, [5 + S]
___AtomicFetchOr64.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		wtth (A, B), 64
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		or A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicFetchXor64(__SAtomicArguments*): the object's value to the result, then the object xor the value to the object.
___AtomicFetchXor64:
		cpy A, [5 + S]
___AtomicFetchXor64.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		wtth (A, B), 64
		cpy B, [Y]
		sep (e, l)
		cpy A, [X]
		cpy [V], A
		xor A, B
		cpy [X], A
		pul P
		pul V
		ret

; void __AtomicExchange8(__SAtomicArguments*): the value to the object, its value before to the result.
___AtomicExchange8:
		cpy A, [5 + S]
___AtomicExchange8.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:8
		sep (e, l)
		cpyx A, [X]:8
		cpyx [X]:8, B
		cpyx [V]:8, A
		pul P
		pul V
		ret

; void __AtomicFetchAdd8(__SAtomicArguments*): the object's value to the result, then the object plus the value to the object.
___AtomicFetchAdd8:
		cpy A, [5 + S]
___AtomicFetchAdd8.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:8
		sep (e, l)
		cpyx A, [X]:8
		cpyx [V]:8, A
		add A, B
		cpyx [X]:8, A
		pul P
		pul V
		ret

; void __AtomicFetchSub8(__SAtomicArguments*): the object's value to the result, then the object less the value to the object.
___AtomicFetchSub8:
		cpy A, [5 + S]
___AtomicFetchSub8.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:8
		sep (e, l)
		cpyx A, [X]:8
		cpyx [V]:8, A
		sub A, B
		cpyx [X]:8, A
		pul P
		pul V
		ret

; void __AtomicFetchAnd8(__SAtomicArguments*): the object's value to the result, then the object and the value to the object.
___AtomicFetchAnd8:
		cpy A, [5 + S]
___AtomicFetchAnd8.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:8
		sep (e, l)
		cpyx A, [X]:8
		cpyx [V]:8, A
		and A, B
		cpyx [X]:8, A
		pul P
		pul V
		ret

; void __AtomicFetchOr8(__SAtomicArguments*): the object's value to the result, then the object or the value to the object.
___AtomicFetchOr8:
		cpy A, [5 + S]
___AtomicFetchOr8.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:8
		sep (e, l)
		cpyx A, [X]:8
		cpyx [V]:8, A
		or A, B
		cpyx [X]:8, A
		pul P
		pul V
		ret

; void __AtomicFetchXor8(__SAtomicArguments*): the object's value to the result, then the object xor the value to the object.
___AtomicFetchXor8:
		cpy A, [5 + S]
___AtomicFetchXor8.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:8
		sep (e, l)
		cpyx A, [X]:8
		cpyx [V]:8, A
		xor A, B
		cpyx [X]:8, A
		pul P
		pul V
		ret

; void __AtomicExchange16(__SAtomicArguments*): the value to the object, its value before to the result.
___AtomicExchange16:
		cpy A, [5 + S]
___AtomicExchange16.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:16
		sep (e, l)
		cpyx A, [X]:16
		cpyx [X]:16, B
		cpyx [V]:16, A
		pul P
		pul V
		ret

; void __AtomicFetchAdd16(__SAtomicArguments*): the object's value to the result, then the object plus the value to the object.
___AtomicFetchAdd16:
		cpy A, [5 + S]
___AtomicFetchAdd16.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:16
		sep (e, l)
		cpyx A, [X]:16
		cpyx [V]:16, A
		add A, B
		cpyx [X]:16, A
		pul P
		pul V
		ret

; void __AtomicFetchSub16(__SAtomicArguments*): the object's value to the result, then the object less the value to the object.
___AtomicFetchSub16:
		cpy A, [5 + S]
___AtomicFetchSub16.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:16
		sep (e, l)
		cpyx A, [X]:16
		cpyx [V]:16, A
		sub A, B
		cpyx [X]:16, A
		pul P
		pul V
		ret

; void __AtomicFetchAnd16(__SAtomicArguments*): the object's value to the result, then the object and the value to the object.
___AtomicFetchAnd16:
		cpy A, [5 + S]
___AtomicFetchAnd16.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:16
		sep (e, l)
		cpyx A, [X]:16
		cpyx [V]:16, A
		and A, B
		cpyx [X]:16, A
		pul P
		pul V
		ret

; void __AtomicFetchOr16(__SAtomicArguments*): the object's value to the result, then the object or the value to the object.
___AtomicFetchOr16:
		cpy A, [5 + S]
___AtomicFetchOr16.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:16
		sep (e, l)
		cpyx A, [X]:16
		cpyx [V]:16, A
		or A, B
		cpyx [X]:16, A
		pul P
		pul V
		ret

; void __AtomicFetchXor16(__SAtomicArguments*): the object's value to the result, then the object xor the value to the object.
___AtomicFetchXor16:
		cpy A, [5 + S]
___AtomicFetchXor16.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [8 + V]
		cpy V, [12 + V]
		psh P
		cpyx B, [Y]:16
		sep (e, l)
		cpyx A, [X]:16
		cpyx [V]:16, A
		xor A, B
		cpyx [X]:16, A
		pul P
		pul V
		ret

; bool __AtomicCompareExchange8(__SAtomicArguments*): the value to the object if it holds the expected value, else the object's value to the expected.
___AtomicCompareExchange8:
		cpy A, [5 + S]
___AtomicCompareExchange8.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [4 + V]
		psh P
		sep (e, l)
		cpyx A, [X]:8
		cpyx B, [Y]:8
		cmp A, B
		brac z, AtomicCompareExchange8Differs
		cpy V, [8 + V]
		cpyx B, [V]:8
		cpyx [X]:8, B
		pul P
		pul V
		cpy A, 1
		ret
AtomicCompareExchange8Differs:
		cpyx [Y]:8, A
		pul P
		pul V
		cpy A, 0
		ret

; bool __AtomicCompareExchange16(__SAtomicArguments*): the value to the object if it holds the expected value, else the object's value to the expected.
___AtomicCompareExchange16:
		cpy A, [5 + S]
___AtomicCompareExchange16.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [4 + V]
		psh P
		sep (e, l)
		cpyx A, [X]:16
		cpyx B, [Y]:16
		cmp A, B
		brac z, AtomicCompareExchange16Differs
		cpy V, [8 + V]
		cpyx B, [V]:16
		cpyx [X]:16, B
		pul P
		pul V
		cpy A, 1
		ret
AtomicCompareExchange16Differs:
		cpyx [Y]:16, A
		pul P
		pul V
		cpy A, 0
		ret

; bool __AtomicCompareExchange32(__SAtomicArguments*): the value to the object if it holds the expected value, else the object's value to the expected.
___AtomicCompareExchange32:
		cpy A, [5 + S]
___AtomicCompareExchange32.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [4 + V]
		psh P
		sep (e, l)
		cpyx A, [X]:32
		cpyx B, [Y]:32
		cmp A, B
		brac z, AtomicCompareExchange32Differs
		cpy V, [8 + V]
		cpyx B, [V]:32
		cpyx [X]:32, B
		pul P
		pul V
		cpy A, 1
		ret
AtomicCompareExchange32Differs:
		cpyx [Y]:32, A
		pul P
		pul V
		cpy A, 0
		ret

; bool __AtomicCompareExchange64(__SAtomicArguments*): the value to the object if it holds the expected value, else the object's value to the expected.
___AtomicCompareExchange64:
		cpy A, [5 + S]
___AtomicCompareExchange64.a:
		psh V
		cpy V, A
		cpy X, [V]
		cpy Y, [4 + V]
		psh P
		wtth (A, B), 64
		sep (e, l)
		cpyx A, [X]:64
		cpyx B, [Y]:64
		cmp A, B
		brac z, AtomicCompareExchange64Differs
		cpy V, [8 + V]
		cpyx B, [V]:64
		cpyx [X]:64, B
		pul P
		pul V
		cpy A, 1
		ret
AtomicCompareExchange64Differs:
		cpyx [Y]:64, A
		pul P
		pul V
		cpy A, 0
		ret
