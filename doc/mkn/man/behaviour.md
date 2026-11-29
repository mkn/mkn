# Build behaviour

## Language (HELP WANTED!)

English is the default language.
To activate another language run:

```sh
mkn clean build -a MKN_LANG=fr
```

## Incremental builds

A build compiles only the units whose objects are not up to date. Each compile writes a dependency
file beside its object (`<object>.d`: the files the compile read, from the compiler: `-MMD -MF` for
gcc / clang / nvcc, `-sourceDependencies` for MSVC), and the profile's `./bin/<profile>/.mkn/deps`
records, per object, its compile command and those files.

An object is compiled again when it is missing, has no record, its command changed (flags,
defines, `-a`, `-O` / `-g` / `-W`), or a file it read changed. A file whose write time and size are
as recorded is unchanged; otherwise its content is compared (FNV-1a), so a touched file, or a branch
switched and back, compiles nothing. C++ module importers compile again when an interface they
import does ([modules](modules.md#incremental-builds)).

A record of a source no longer built goes with its object and dependency file, so it is not linked.

A dry run (`-R`) prints the commands of what would compile.

System headers (`-isystem` directories, the compiler's own) are not in gcc / clang dependency
files (`-MMD`): an object built against one that changed (a toolchain or SDK upgraded) needs
`clean`. Units of a compiler without dependency files compile every time. A failed unit compiles again
next time.

The settings property `mkn.compile.incremental: false` (or `-X mkn.compile.incremental=false`)
compiles everything and drops the records, as does `--nodes`. The clean command deletes them too.

## Initialising scripts

After a missing dependency is retrieved for the first time, an initial setup script is run to put the repository in the desired state.
The type of file differs per OS, the rules are thus.

| OS      | Script |
|---------|--------|
| Windows | `./mkn.bat` |
| Linux   | `./mkn.nix.sh`, or if missing, `./mkn.sh` |
| BSD     | `./mkn.bsd.sh`, or if missing, `./mkn.sh` |

This can be disabled by compiling with the argument `-D_MKN_REMOTE_EXEC_=0`

## Default build command

If the first line of mkn.yaml starts with `#! `,
the subsequent string is used as the default command if mkn is executed with zero arguments or commands (`-C` is allowed).

```yaml
#! clean build -Kl -pthread

name: example
version: version
main: cpp.cpp
```

## Debug / optimization and warning flags

Options `-O` / `-g` / `-W` are provided to pass compiler and linker specific arguments for Optimizations, Debug symbols and warnings.

For each argument "9" is the highest value - and 0 is the lowest and is considered to be "disable"

- For optimizations - 9 will try to create programs optimized for the compiling machine.
- For debug - 9 will have the highest debugging - while 0 will be considered to disable. i.e. `-g 0` might have less debugging than without `-g` at all.
- For warnings - 8 is default when no value is given - 9 will include failure for any warnings when possible.
