#!/usr/bin/env python3
"""Assembles the SDRAM Board's microcode, SDRAM Board.txt, into SDRAM Board.bin, and checks it.

    python3 Microcode.py [-check] [listing]

The image is 4096 words of four bytes, the fourth unused, as the driver writes them to the board's Microcode Data.  The
word at an address is the microword of the state that is next: the address is the state now, by 64, and the six
conditions.  An address of no state gives IDLE.

The check runs copies on a model of the board and its SDRAMs: every byte must come to where it should and no other be
changed, and every command must be one that the SDRAM allows then, by the AS4C32M8SA-6's datasheet.  With -check the image
isn't written.
"""

import pathlib
import random
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent

#The address's lowest bits, and the microword's bits from its first byte's lowest (see SDRAMBoardPlan.txt).
CONDITIONS = ["Last", "Count End", "Refresh Due", "Go", "Direction", "Initialise"]
STATE_BITS = 6
SIGNALS = {"Idle": 6, "Done": 7, "~RAS": 8, "~CAS": 9, "~WE": 10, "CKE": 11, "DQ Enable": 12, "All Chips": 13, "Row": 14,
           "Column A10": 15, "SDRAM Count": 16, "Step Always": 17, "Step Unless Last": 18, "Transfer": 19, "Main Read": 20,
           "Drive D": 21, "Own Main": 22, "Refresh Clear": 23}
#Which of ~RAS, ~CAS and ~WE are low.
COMMANDS = {"NOP": "", "ACTIVATE": "R", "READ": "C", "WRITE": "CW", "STOP": "W", "PRECHARGE": "RW", "REFRESH": "RC", "MODE": "RCW"}
NAMES = {strobes: name for name, strobes in COMMANDS.items()}


class Mistake(Exception):
    pass


def parse_next(text):
    """A state's name, or (condition, next if it's high, next if it's low)."""
    tokens = [token.strip() for token in re.split(r"([?:()])", text) if token.strip()]

    def term():
        if not tokens:
            raise Mistake("there is no next state")
        if tokens[0] == "(":
            tokens.pop(0)
            found = term()
            if not tokens or tokens.pop(0) != ")":
                raise Mistake("a ( has no )")
            return found
        name = tokens.pop(0)
        if not tokens or tokens[0] != "?":
            return name
        if name not in CONDITIONS:
            raise Mistake("%s isn't a condition" % name)
        tokens.pop(0)
        high = term()
        if not tokens or tokens.pop(0) != ":":
            raise Mistake("%s? has no :" % name)
        return (name, high, term())

    found = term()
    if tokens:
        raise Mistake("%s is left over" % " ".join(tokens))
    return found


def choose(following, conditions):
    while isinstance(following, tuple):
        following = following[1] if conditions >> CONDITIONS.index(following[0]) & 1 else following[2]
    return following


def names_in(following):
    return names_in(following[1]) + names_in(following[2]) if isinstance(following, tuple) else [following]


def read_listing(path):
    """The states in order: (name, word, next)."""
    states = []
    for number, line in enumerate(path.read_text().splitlines(), 1):
        line = line.split(";", 1)[0] if line.lstrip().startswith(";") else line
        if not line.strip():
            continue
        try:
            if ":" not in line or line.split(":", 1)[1].count(";") != 2:
                raise Mistake("a state is <name>: <command>; <signals>; <next>")
            name, rest = line.split(":", 1)
            command, signals, following = [part.strip() for part in rest.split(";")]
            if command not in COMMANDS:
                raise Mistake("%s isn't a command" % command)
            word = len(states)
            for strobe, signal in zip("RCW", ["~RAS", "~CAS", "~WE"]):
                word |= 0 if strobe in COMMANDS[command] else 1 << SIGNALS[signal]
            for signal in filter(None, (signal.strip() for signal in signals.split(","))):
                if signal not in SIGNALS or signal.startswith("~"):
                    raise Mistake("%s isn't a signal" % signal)
                word |= 1 << SIGNALS[signal]
            if name.strip() in [state[0] for state in states]:
                raise Mistake("there is another %s" % name.strip())
            states.append((name.strip(), word, parse_next(following)))
        except Mistake as mistake:
            sys.exit("%s:%d: %s" % (path.name, number, mistake))
    known = [state[0] for state in states]
    if not states or len(states) > 1 << STATE_BITS:
        sys.exit("%s: %d states, and there can be 1 to %d" % (path.name, len(states), 1 << STATE_BITS))
    for name, _, following in states:
        for other in names_in(following):
            if other not in known:
                sys.exit("%s: %s goes to %s, which isn't a state" % (path.name, name, other))
    reached = {known[0]}
    while True:
        more = {other for name, _, following in states if name in reached for other in names_in(following)} - reached
        if not more:
            break
        reached |= more
    for name in known:
        if name not in reached:
            sys.exit("%s: nothing goes to %s" % (path.name, name))
    return states


def make_words(states):
    word_of = {name: word for name, word, _ in states}
    words = []
    for address in range(1 << STATE_BITS + len(CONDITIONS)):
        state, conditions = address >> len(CONDITIONS), address & (1 << len(CONDITIONS)) - 1
        words.append(word_of[choose(states[state][2], conditions)] if state < len(states) else states[0][1])
    return words


#The AS4C32M8SA-6's times, in nanoseconds.
T_RCD, T_RP, T_RRD, T_WR, T_RC, T_MRD, T_RAS, T_RAS_MOST, T_REFI = 18, 18, 12, 12, 60, 12, 42, 120000, 7800
T_XSR = T_RC + 1.5
LATENCY = 2
MODE = 0x027            #Full page, sequential, CAS latency 2.
ROW_BITS, COLUMN_BITS, BANK_BITS = 13, 10, 2


class Sdram:
    """One chip.  Its clock's rises are given to it with the command that is there then."""

    def __init__(self, number):
        self.number, self.bytes = number, {}
        self.open = [None] * 4
        self.activated, self.precharged, self.written = [-1e9] * 4, [-1e9] * 4, [-1e9] * 4
        self.busy_until, self.busy_why = -1e9, ""
        self.mode, self.precharged_all, self.refreshes = None, False, 0
        self.burst, self.asleep, self.cke = None, None, False
        self.reads = {}     #By the clock edge it's read at, the byte.

    def rule(self, ok, text):
        if not ok:
            raise Mistake("chip %d: %s" % (self.number, text))

    def edge(self, index, now, cke, selected, command, bank, address, masked, data):
        entering = self.cke and not cke
        if not self.cke:
            if cke:
                self.rule(self.asleep is None or now - self.asleep >= T_RAS, "Self Refresh was left within tRAS")
                self.busy_until, self.busy_why = now + T_XSR, "tXSR after Self Refresh"
                self.rule(not selected or command == "NOP", "%s as CKE goes high" % command)
            self.cke, self.asleep = cke, None if cke else self.asleep
            return
        self.cke = cke
        command = command if selected else "NOP"
        if command != "NOP":
            self.rule(now >= self.busy_until, "%s is sooner than %s" % (command, self.busy_why))
        if entering:
            self.rule(command == "REFRESH", "CKE goes low with %s, so it isn't in Self Refresh" % command)
        for opened in range(4):
            self.rule(self.open[opened] is None or now - self.activated[opened] <= T_RAS_MOST, "a row is open longer than tRAS's most")
        if command == "ACTIVATE":
            self.rule(self.mode is not None, "ACTIVATE before the mode is set")
            self.rule(self.open[bank] is None, "ACTIVATE of a bank that is open")
            self.rule(now - self.precharged[bank] >= T_RP, "ACTIVATE within tRP")
            self.rule(now - self.activated[bank] >= T_RC, "ACTIVATE within tRC")
            self.rule(now - max(self.activated) >= T_RRD, "ACTIVATE within tRRD")
            self.open[bank], self.activated[bank] = address, now
        elif command in ("READ", "WRITE"):
            self.rule(self.open[bank] is not None, "%s of a bank that isn't open" % command)
            self.rule(now - self.activated[bank] >= T_RCD, "%s within tRCD" % command)
            self.rule(not address >> 10 & 1, "%s with A10 high, which precharges" % command)
            self.burst = (command, bank, address & (1 << COLUMN_BITS) - 1, index)
        elif command == "STOP":
            self.burst = None
        elif command == "PRECHARGE":
            for closing in range(4) if address >> 10 & 1 else [bank]:
                if self.open[closing] is not None:
                    self.rule(now - self.activated[closing] >= T_RAS, "PRECHARGE within tRAS")
                    self.rule(now - self.written[closing] >= T_WR, "PRECHARGE within tWR")
                    self.open[closing], self.precharged[closing] = None, now
            self.precharged_all = self.precharged_all or bool(address >> 10 & 1)
            if self.burst is not None and self.open[self.burst[1]] is None:
                self.burst = None
        elif command in ("REFRESH", "MODE"):
            self.rule(self.open == [None] * 4, "%s with a row open" % command)
            self.rule(now - max(self.precharged) >= T_RP, "%s within tRP" % command)
            self.rule(self.precharged_all, "%s before every bank has been precharged" % command)
            if command == "REFRESH":
                self.refreshes += 1
                self.busy_until, self.busy_why = now + T_RC, "tRFC after REFRESH"
                self.asleep = now if entering else None
            else:
                self.rule(self.refreshes >= 2, "MODE before two refreshes")
                self.rule(address | bank << ROW_BITS == MODE, "the mode is $%X" % address)
                self.mode = address
                self.busy_until, self.busy_why = now + T_MRD, "tMRD after MODE"
        if self.burst is not None:
            kind, bank, column, first = self.burst
            place = (bank, self.open[bank], column + index - first & (1 << COLUMN_BITS) - 1)
            if kind == "READ":
                #Its DQM is looked at two clocks before the byte is out, which is this one.
                self.reads[index] = None if masked else self.bytes.get(place, "?")
            elif not masked:
                self.rule(data is not None, "a byte is written that nothing drives")
                self.bytes[place], self.written[bank] = data, now


class Board:
    """The SDRAM Board from its registers to its sockets, a Sequencer CLK at a time.  The SDRAMs' clock rises in the
    middle of each."""

    def __init__(self, words, clock, chips=4):
        self.words, self.clock = words, clock
        self.chips = [Sdram(number) for number in range(chips)]
        self.word, self.conditions, self.now = 0, dict.fromkeys(CONDITIONS, 0), 0
        self.request = self.sync = self.column_end = 0
        self.transfers = [0, 0, 0]
        self.sdram = self.main_address = self.count = self.column = self.timer = 0
        self.main, self.write_register, self.read_register = {}, None, None
        self.done, self.strobes, self.trail = 0, [], []

    def signal(self, name):
        return self.word >> SIGNALS[name] & 1

    def command(self, sdram, main, count, direction, initialise):
        self.sdram, self.main_address, self.count = sdram, main, -count & 0xFFFF
        self.column = sdram & 0xFFFF
        self.conditions["Direction"], self.conditions["Initialise"] = direction, initialise
        self.request, self.done = 1, 0

    def bus(self):
        """What the SDRAMs drive as a clock begins: the byte read an edge and a half before, still held to the next edge."""
        found = [chip.reads.get(self.now - 2) for chip in self.chips]
        found = [value for value in found if value is not None]
        if len(found) > 1:
            raise Mistake("two chips drive the SDRAM bus")
        return found[0] if found else None

    def step(self):
        now, on, signal = self.now, self.conditions, self.signal
        self.trail = self.trail[-11:] + [self.word & (1 << STATE_BITS) - 1]
        counting = signal("Step Always") | signal("Step Unless Last") & (1 - on["Last"])
        writing = self.transfers[2]

        #The main bus, in the middle of the clock: a read is held as its strobe ends, after the SDRAMs' clock.
        if (signal("Main Read") or writing) and not signal("Own Main"):
            raise Mistake("main memory is used without Own Main")
        if signal("Main Read") and writing:
            raise Mistake("main memory is read and written at once")
        if writing:
            self.main[self.main_address] = self.read_register
            self.strobes.append(self.main_address)

        #The SDRAMs' clock.
        row = self.sdram >> COLUMN_BITS + BANK_BITS & (1 << ROW_BITS) - 1
        address = row if signal("Row") else self.sdram & (1 << COLUMN_BITS) - 1 | signal("Column A10") << 10
        strobes = "".join(letter for letter, name in zip("RCW", ["~RAS", "~CAS", "~WE"]) if not signal(name))
        chosen = self.sdram >> COLUMN_BITS + BANK_BITS + ROW_BITS & 3
        for chip in self.chips:
            selected = signal("All Chips") or signal("CKE") and chip.number == chosen
            chip.edge(now, (now + 0.5) * self.clock, signal("CKE"), selected, NAMES[strobes], self.sdram >> COLUMN_BITS & 3,
                      address, not signal("DQ Enable"), self.write_register if signal("Drive D") else None)
        if signal("Drive D") and any(chip.reads.get(now - 1) is not None for chip in self.chips):
            raise Mistake("the write register and an SDRAM drive the SDRAM bus")
        if signal("Main Read"):
            self.write_register = self.main.get(self.main_address, "?")
        self.done |= signal("Done")

        #The next Sequencer CLK: everything takes what the last clock had.
        due = int(self.timer & 31 == 31 or on["Refresh Due"] and not signal("Refresh Clear"))
        count_end, column_end = int(counting and self.count == 0xFFFF), int(counting and self.column & 1023 == 1023)
        self.request &= signal("Idle")
        following = self.words[(self.word & (1 << STATE_BITS) - 1) << len(CONDITIONS) |
                               sum(on[name] << bit for bit, name in enumerate(CONDITIONS))]
        on["Go"], self.sync = self.sync, self.request
        self.transfers = [signal("Transfer")] + self.transfers[:2]
        self.main_address = self.main_address + (writing or counting and signal("Main Read")) & 0xFFFFFF
        self.sdram = self.sdram + signal("SDRAM Count") & (1 << 27) - 1
        self.count, self.column = self.count + counting & 0xFFFF, self.column + counting & 0xFFFF
        self.timer += 1
        on["Refresh Due"], on["Count End"], on["Last"] = due, count_end, count_end | column_end | due
        self.word, self.now = following, now + 1
        self.read_register = self.bus()

    def run(self, most):
        started = self.now
        while not (self.done and self.signal("Idle") and not self.request):
            self.step()
            if self.now - started > most:
                raise Mistake("it isn't done after %d clocks" % most)
        for _ in range(3):
            self.step()
        return self.now - started


def split(address):
    """The chip and the place in it of a byte of the SDRAM."""
    return address >> 25 & 3, (address >> COLUMN_BITS & 3, address >> 12 & (1 << ROW_BITS) - 1, address & 1023)


def check_copy(board, sdram, main, count, out):
    """One copy, each byte and those beside it looked at.  The clocks it took."""
    around = range(-4, count + 4)
    for offset in around:
        chip, place = split(sdram + offset & (1 << 27) - 1)
        board.chips[chip].bytes[place] = ("SDRAM", offset)
        board.main[main + offset & 0xFFFFFF] = ("main", offset)
    refreshed = [chip.refreshes for chip in board.chips]
    board.command(sdram, main, count, out, 0)
    clocks = board.run(count * 4 + 200)
    for offset in around:
        chip, place = split(sdram + offset & (1 << 27) - 1)
        inside = 0 <= offset < count
        for memory, there, copied in (("the SDRAM", board.chips[chip].bytes[place], inside and not out),
                                      ("main memory", board.main[main + offset & 0xFFFFFF], inside and out)):
            source = "main" if memory == "the SDRAM" else "SDRAM"
            wanted = (source if copied else "main" if source == "SDRAM" else "SDRAM", offset)
            if there != wanted:
                raise Mistake("byte %d of %s is %s, and should be byte %d of %s" % (offset, memory,
                              "byte %d of %s" % (there[1], there[0]) if isinstance(there, tuple) else "nothing that was read", offset, wanted[0]))
    #At the slowest Main CLK that the refresh timer allows for, 8.2MHz.
    owed = int(clocks * 2 / 0.0082 / T_REFI)
    for chip, before in zip(board.chips, refreshed):
        if chip.refreshes - before < owed:
            raise Mistake("%d refreshes in %d clocks, and at 8.2MHz %d are owed" % (chip.refreshes - before, clocks, owed))
        if chip.cke:
            raise Mistake("chip %d isn't left in Self Refresh" % chip.number)
    return clocks


def check(states, words):
    """At 25MHz, the fastest clock the board is for: a Sequencer CLK is 80ns."""
    chance = random.Random(65)
    board = Board(words, 80)
    copies = [(address, count) for count in (1, 2, 3, 4, 31, 32, 33, 64, 140) for address in (0, 1021, 1022, 1023, 4095, 0x1FFFFFE, 0x3FFFFFF)]
    copies += [(chance.randrange(1 << 27), chance.randrange(1, 600)) for _ in range(150)] + [(0x2345678, 4096)]
    about = "Initialise"
    took = {}
    try:
        for _ in range(chance.randrange(3, 40)):
            board.step()
        board.command(MODE << 12, 0, 1, 0, 1)
        board.run(50)
        for address, count in copies:
            for out in (0, 1):
                #Copies begin at any time in the refresh timer.
                for _ in range(chance.randrange(1, 40)):
                    board.step()
                about = "%d bytes %s SDRAM $%07X" % (count, "from" if out else "to", address)
                took[count, out] = check_copy(board, address, chance.randrange(1 << 24), count, out)
    except Mistake as mistake:
        sys.exit("%s: %s\n    after %s" % (about, mistake, " ".join(states[state][0] if state < len(states) else "?" for state in board.trail)))
    print("%d states.  %d copies are right.  140 bytes take %d clocks to the SDRAM and %d from it, 4096 take %d and %d." %
          (len(states), len(copies) * 2, took[140, 0], took[140, 1], took[4096, 0], took[4096, 1]))


def main(arguments):
    checking = "-check" in arguments
    names = [argument for argument in arguments if argument != "-check"]
    path = pathlib.Path(names[0]) if names else HERE / "SDRAM Board.txt"
    states = read_listing(path)
    words = make_words(states)
    check(states, words)
    if not checking:
        path.with_suffix(".bin").write_bytes(b"".join(word.to_bytes(4, "little") for word in words))


main(sys.argv[1:])
