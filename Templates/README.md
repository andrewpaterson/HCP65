# Templates

Programs to start from, each a folder HCP65-IDE's File, New, Project makes a project of (its `templates.md`, New
Projects): it copies the folder, puts the project's name in place of the template's word in the names and the text,
gives the projects new GUIDs and writes the paths that lead out of the folder (to HCP65's libraries, the kernal, Boot)
again from where the project is made.  Each folder builds as it is, with HCP65-IDE or `hcp65build`.

A template is a folder with a `Template.xml` in it, which isn't copied:

```xml
<ProjectTemplate Name="Coprocessor program" Word="Squares" Open="Squares.hcp65workspace">
  <Description>What New Project shows.</Description>
  <Keep>text the word is left alone in</Keep>
</ProjectTemplate>
```

The name replaces the word in three forms (`Mandel` for `Squares`, `mandel` for `squares`, `MANDEL` for `SQUARES`),
only as a whole word or a whole part of a name (`SSquaresJob`, `squares.cop`, `SQUARES_ID`); write the template's
comments so the word is only ever the program's name.  `Open` is what is opened after.

- `Coprocessor`: a coprocessor program and its host.  `Squares.hcp65workspace` opens both solutions:
  `Squares` builds `squares.cop`, a program for a Coprocessor Board's processor, and `Host` builds `host.exe`, which
  loads it into a coprocessor, gives it a job and checks the result.  `SquaresJob.h` is the job block they share.
  Host's project references Squares's, so building the workspace builds `squares.cop` first.  Host's run
  configuration, `Squares`, debugs both on the emulator's `Machines/Coprocessor.xml` with F5, from a card
  (`Host.hcp65card`) made from the blank image with the kernal, `COPROC.DRV`, `host.exe` and `squares.cop` on it: build
  `Boot`, `Kernal` and `Drivers/CoprocessorBoard` (Release) once first.  TestHCP65Lib's
  `TestHCP65KernalCoprocessorTemplate` builds both and runs them on the emulator.  The website's
  `hcp65/coprocessors.md` is how to write one.
- `Program`: a program the kernal runs.  `Hello.hcp65workspace` opens `Hello`, which builds `hello.exe`: it prints a
  line and ends with 0.  Its run configuration, `Hello`, debugs it on the emulator's default machine with F5, from a
  card (`Hello.hcp65card`) made from the blank image with the kernal, the UART and Video Boards' drivers, the console's
  font and `hello.exe` on it.  `STARTUP.TXT` runs `hello.exe` and sends the console to the UART too (`console uart`),
  so its line is on the emulator's screen and in what the emulator prints: build `Boot`, `Kernal`,
  `Drivers/UARTBoard` and `Drivers/VideoBoard` (Release) once first.  TestHCP65Lib's `TestHCP65KernalProgramTemplate` builds it and runs
  it on the emulator.

| Files | Are | From |
|---|---|---|
| `**/*.hcp65workspace` | Source | Written here: the workspace a project made from the template is opened as. |
| `*/Template.xml` | Source | Written here: what New Project makes of the folder. |
