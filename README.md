# QB64 Phoenix Edition

![QB64-PE](source/peLogo.png)

QB64 is a modern extended BASIC+OpenGL language that retains QB4.5/QBasic compatibility and compiles native binaries for Windows (7 and up), Linux and macOS (Catalina and up).

The [Phoenix Edition](https://www.qb64phoenix.com) is one of the new offshoots created when the old project related pages went offline in April 2022, but note this is still the same programming language and we'll continue development in the spirits of our predecessors. More than that, after four years this seems to be the only offshoot remaining under active development.

## Table of Contents

1. [Installation](#installation)
    1. [Windows](#windows)
    2. [macOS](#macos)
    3. [Linux](#linux)

2. [Usage](#usage)
3. [Additional Information](#additional-information)

## Installation

Download the appropriate package for your operating system over at <https://github.com/QB64-Phoenix-Edition/QB64pe/releases/latest>

### Windows

Make sure to extract the package contents to a folder with full write permissions (failing to do so may result in IDE or compilation errors).

* It is advisable to whitelist the 'qb64pe' folder in your antivirus/antimalware software *

### macOS

Before using QB64-PE make sure to install the Xcode command line tools with:

```bash
xcode-select --install
```

Run ```./setup_osx.command``` to compile QB64-PE for your OS version. This also creates ```QB64-PE.app```, which can be moved to the Applications folder or added to the Dock. It uses the folder QB64-PE was compiled in, so that folder has to stay where it is. If you move it, run ```./setup_osx.command``` again.

To also get an application bundle for the programs you compile, enable _Create macOS application bundle_ in _Options > Compiler Settings_, or use ```-f:MacAppBundle=true``` on the command line. The bundle uses the icon specified with ```$EXEICON```. See [the build system documentation](docs/build-system.md#macos-application-bundles) for details.

### Linux

Compile QB64-PE with ```./setup_lnx.sh```.

Dependencies should be automatically installed. Required packages include OpenGL, ALSA and the GNU C++ Compiler.

## Usage

Run the ```qb64pe``` executable to launch the IDE, which you can use to edit your .BAS files. From there, hit F5 to compile and run your code.

To generate a binary without running it, hit F11.

Additionally, if you do not wish to use the integrated IDE and to only compile your program, you can use the following command-line calls:

```qb64pe -c yourfile.bas```

```qb64pe -c yourfile.bas -o outputname.exe```

Replacing `-c` with `-x` will compile without opening a separate compiler window.

## Additional Information

More about QB64-PE at our wiki: <https://qb64phoenix.com/qb64wiki>

We have a community forum at: <https://qb64phoenix.com/forum>

Find us on Discord: <https://discord.gg/D2M7hepTSx>

Join us on Reddit: <https://www.reddit.com/r/QB64pe/>
