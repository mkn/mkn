# C++20 modules

maiken builds C++20 named modules with clang (20 or newer, with its `clang-scan-deps`). Nothing
needs turning on: a profile whose sources include module interface units (`.cppm`, `.ccm`,
`.cxxm`, `.c++m`), or whose dependencies built some, is built as below. Other builds are
unchanged.

```yaml
profile:
- name: maths
  src: maths            # .cppm interface units, .cpp units importing them
- name: app
  self: maths           # imports maths' modules
  main: main.cpp
```

The module file types need a compiler in the settings, e.g.

```yaml
file:
  - type: cpp:cppm
    compiler: clang++ -std=c++20
    linker: clang++
```

## Within a profile

1. The profile's C++ units are scanned (`clang-scan-deps -format=p1689`, over a compilation
   database of maiken's own commands at `bin/<profile>/pcm/compile_commands.json`): the modules
   each unit provides and imports.
2. The units compile in waves: a unit waits for the units providing the modules it imports, the
   units of a wave compile at once. An import cycle is an error.
3. An interface unit writes its built module interface beside its object, in one compile
   (`-fmodule-output=bin/<profile>/pcm/<module>.pcm`; a partition `a:b` is `a-b.pcm`). Every unit
   finds them with `-fprebuilt-module-path`.

A unit that fails stops the waves after it: they would import what it did not build.

## Between profiles

A dependency is built before its dependents, so its modules are already built: its
`bin/<profile>/pcm` is a prebuilt module path of every unit of its dependents (`self:` or
`dep:`), as its include directories are.

## ccache

ccache hashes a unit's preprocessed source. An `import` is the same text whatever the module it
reads holds, so ccache would reuse a stale object after an interface changed. A unit that provides
or imports a module is compiled without the settings' launcher prefixes (`ccache ...`); the others
keep them.

## Incremental builds

An import is the same text whatever the interface it reads holds, so an importer's record (see
[incremental builds](behaviour.md#incremental-builds)) also keeps the modules it imports and the
built interfaces it read. An importer compiles again when a unit providing a module it imports
does (an interface within its profile, transitively), or when a dependency's built interface
changed.

## Distributed compilation

`--nodes` sends no units of a profile that builds or imports modules to other hosts: they compile
here, in import order.

## Settings

- `MKN_CLANG_SCAN_DEPS`: the scanner, else `clang-scan-deps` beside the compiler with its version
  suffix (`clang++-22`: `clang-scan-deps-22`).

## Leaving units out

Declared directories may hold units a project never builds, some not compiling. `src:` as a map
leaves them out (`skip:`): [mkn.yaml](yaml.md).

```yaml
  src:
    paths: tpp/mathplot/mplot tpp/mathplot/maths/sm
    skip: tpp/mathplot/mplot/DoubleHexGridVisual.cppm
```

## Not yet

gcc (its module mapper, `.gcm`), MSVC (`.ifc`, `.ixx`) and `import std`.
