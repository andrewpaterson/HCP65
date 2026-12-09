# Templates

Programs to start from: copy a folder, rename what is in it, and build it with HCP65-IDE or `hcp65build`.

- `Coprocessor`: a coprocessor program and its host.  `Coprocessor.hcp65workspace` opens both solutions:
  `Squares` builds `squares.cop`, a program for a Coprocessor Board's processor, and `Host` builds `host.exe`, which
  loads it into a coprocessor, gives it a job and checks the result.  `SquaresJob.h` is the job block they share.
  Host's project references Squares's, so building the workspace builds `squares.cop` first.  TestHCP65Lib's
  `TestHCP65KernalCoprocessorTemplate` builds both and runs them on the emulator.  The website's
  `hcp65/coprocessors.md` is how to write one.

| Files | Are | From |
|---|---|---|
| `**/*.hcp65workspace` | Source | Written here: the workspace a copy is opened as. |
