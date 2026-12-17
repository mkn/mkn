#! /usr/bin/env python3
"""
Behaviour tests: a built mkn against the projects under test/, as dry runs ("build -R", never with
clean, which a dry run still does) so no compiler runs. Each case checks the exit code and text
expected, or not, in the output. C++ modules need their interfaces built (a dry run scans, so its
commands are in import order, but builds nothing): those cases build a copy of test/modules with
clang (20 or newer, with clang-scan-deps), skipped without one.

    python3 test/run.py <path to mkn>

Add a case to CASES, with a project directory under test/ when none fits.
"""

import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

TEST = os.path.dirname(os.path.abspath(__file__))
APPLE = sys.platform == "darwin"
BSD = APPLE or sys.platform.startswith("freebsd")
OS = "nix" if sys.platform.startswith("linux") else "bsd" if BSD else "win"
ARCH = os.environ.get("MKN_ARCH", "x86_64")


def module_clang():
    """clang++ for named modules: MKN_TEST_CLANG, else the newest clang++-N, else clang++, each
    20 or newer with its clang-scan-deps; None without one"""
    names = [os.environ["MKN_TEST_CLANG"]] if "MKN_TEST_CLANG" in os.environ else []
    names += [f"clang++-{v}" for v in range(30, 19, -1)] + ["clang++"]
    for name in names:
        if not shutil.which(name) or not shutil.which(name.replace("clang++", "clang-scan-deps")):
            continue
        try:
            version = subprocess.run([name, "-dumpversion"], capture_output=True, text=True).stdout
        except OSError:
            continue
        if (m := re.match(r"(\d+)", version)) and int(m.group(1)) >= 20:
            return name
    return None


CLANG = None if OS == "win" else module_clang()


def modules(args, ok, has=(), lacks=(), before=(), edit=None):
    """test/modules: a real build of a copy (in a directory with a space), with a settings file for
    CLANG; "before": builds first, then "edit" (file, old, new), then args"""
    return dict(
        before=[[*b, "-t", "4"] for b in before],
        edit=edit,
        name=f"modules {' '.join(args)}",
        cwd=os.path.join(TEST, "modules"),
        copy=True,
        settings=f"""file:
- type: cpp:cppm
  archiver: ar -cr
  compiler: {CLANG} -std=c++20
  linker: {CLANG}
""",
        skip=None if CLANG else "no clang++ 20 or newer with clang-scan-deps",
        args=[*args, "-t", "4"],
        ok=ok,
        has=has,
        lacks=lacks,
    )


def incremental(args, compiled=(), skipped=(), edit=None, remove=None, ok=True, gone=()):
    """test/incremental: a real build of a copy, then edit or remove, then args; "compiled" /
    "skipped": sources a command line ends with, or none does (relative or absolute, any compiler's
    argument order); "gone": globs that must match nothing after"""
    return dict(
        name=f"incremental {' '.join(args)} {edit or remove or ''}".rstrip(),
        cwd=os.path.join(TEST, "incremental"),
        copy=True,
        slashes=True,
        before=[["build", "-t", "4"]],
        edit=edit,
        remove=remove,
        gone=gone,
        args=[*args, "-t", "4"],
        ok=ok,
        has=(),
        lacks=(),
        compiled=compiled,
        skipped=skipped,
    )


def source(profile, settings, ok, has=(), lacks=()):
    """test/source: a src: entry's files without a compiler in the settings file list"""
    return dict(
        slashes=True,
        name=f"source {profile} {settings}",
        cwd=os.path.join(TEST, "source"),
        args=["build", "-R", "-p", profile, "-x", os.path.join(TEST, "source", settings)],
        ok=ok,
        has=has,
        lacks=lacks,
    )


def prop(args=(), has=(), lacks=()):
    """test/property: a project property over a built-in of the same name, -P over both"""
    return dict(
        name=f"property {' '.join(args)}".rstrip(),
        cwd=os.path.join(TEST, "property"),
        args=["build", "-R", *args],
        ok=True,
        has=has,
        lacks=lacks,
    )


def sprop(args=(), ok=True, has=(), lacks=(), stdout=None):
    """test/settings_property: -X over a settings file's property (and those using it), -P not"""
    case = dict(
        name=f"settings property {' '.join(args)}".rstrip(),
        cwd=os.path.join(TEST, "settings_property"),
        args=["build", "-R", "-x", os.path.join(TEST, "settings_property", "dry.yaml"), *args],
        ok=ok,
        has=has,
        lacks=lacks,
    )
    if stdout is not None:
        case["stdout"] = stdout
    return case


def sres(args=(), ok=True, has=(), lacks=(), stdout=None, x=("-X", "flag=x"), p=("-P", "pflag=p"),
         unset=()):
    """test/settings_resolve: top.yaml's properties, its super: file's, -X and -P over values never
    resolved"""
    case = dict(
        name=f"settings resolve {' '.join([*args, *x, *p])}".rstrip(),
        cwd=os.path.join(TEST, "settings_resolve"),
        args=[*(args or ["build", "-R"]), "-x", "top.yaml", *x, *p],
        ok=ok,
        has=has,
        lacks=lacks,
        unset=unset,  # environment variables over the settings file (MKN_WITH_BIN)
    )
    if stdout is not None:
        case["stdout"] = stdout
    return case


# the default settings file (a fresh HOME) of a project run with no arguments, its header line
#  running mkn again: its own properties resolved again from what they extend
HEADER_SETTINGS = """super:
  - with space/base
property:
  sdk: ${sdk}/v2
env:
  - SR_V=x
file:
- type: cpp:cxx:cc
  archiver: ar -cr
  compiler: g++ -DSDK=${sdk}
  linker: g++
"""


def pub(project, args=(), ok=True, has=(), lacks=(), once=()):
    """test/pub_arg: pub_arg compile arguments of a project and its dependents"""
    return dict(
        name=f"pub_arg {project} {' '.join(args)}".rstrip(),
        cwd=os.path.join(TEST, "pub_arg", project),
        args=["build", "-R", *args, "-x", os.path.join(TEST, "pub_arg", "settings.yaml")],
        ok=ok,
        # whole arguments: -DBASE_PUB is neither -DBASE_PUB_X nor in -DWRAPPED=-DBASE_PUB
        has=[f" -D{d} " for d in has] if ok else has,
        lacks=[f" -D{d} " for d in lacks],
        once=[f" -D{d} " for d in once],
    )


SOURCES = ["src/a.cpp", "src/b.cpp", "main.cpp"]  # test/incremental
BASE_STATIC = ["BASE_PUB", "BASE_OS", "BASE_STATIC", "BASE_GXX"]

# walk's archive on a link line: -lwalk (gcc, clang) or walk.lib (MSVC's link)
LIB_WALK = ("-lwalk", "walk.lib")

CASES = [
    # settings files' properties: their own, -X replacing them and those built from them, -P not
    sprop(has=["-DSP_FLAG=from_file ", "-DSP_DERIVED=from_file_derived "]),
    sprop(["-X", "flag=from_x"], has=["-DSP_FLAG=from_x ", "-DSP_DERIVED=from_x_derived "],
          lacks=["from_file"]),
    sprop(["-P", "flag=from_p"], has=["-DSP_FLAG=from_file "], lacks=["from_p"]),
    # -P of a built-in: the project's, settings files keep the built-in
    sprop(["-P", "OS=from_p"], has=["-DSP_OS="], lacks=["from_p"]),
    sprop(has=[f"-DSP_ARCH={ARCH}_sp "]),
    # mkn.sys.* and mkn.user.* cannot be set: not in a settings file, nor with -X or -P
    dict(name="settings property fixed", cwd=os.path.join(TEST, "settings_property"),
         args=["build", "-R", "-x", os.path.join(TEST, "settings_property", "fixed.yaml")],
         ok=False, has=["'mkn.sys.os' in", "cannot be set"], lacks=[]),
    sprop(["-X", "mkn.user.home=x"], ok=False, has=["'mkn.user.home' in -X", "cannot be set"]),
    dict(name="settings property -G OS -P", cwd=os.path.join(TEST, "settings_property"),
         args=["-G", "OS", "-P", "OS=from_p"], ok=True, has=[], lacks=[], stdout="from_p"),
    # maiken's own settings properties are -X, -P says so
    sprop(["-P", "mkn.with.bin=1"], ok=False, has=["use -X mkn.with.bin=1"]),
    dict(name="settings property -G mkn.with.bin -X", cwd=os.path.join(TEST, "settings_property"),
         args=["-G", "mkn.with.bin", "-X", "mkn.with.bin=1"], ok=True, has=[], lacks=[], stdout="1"),
    # settings files' properties: a super: list item with a space, ${MKN_REPO} in a super: file the
    #  chain's local: repo, an env: entry replaced by $NAME_X never resolved
    sres(has=["-DSDK=/opt/sdk/v2 ", "local_repo", "-DFLAG=x ", "-DPFLAG=p "]),
    # -X and -P: the value they replace never resolved
    sres(x=(), ok=False, has=["'not_defined' has not been defined"]),
    sres(p=(), ok=False, has=["'not_defined' has not been defined"]),
    # mkn.with.bin resolved, -X of the property it uses; a settings key: the settings file's
    sres(["-G", "mkn.with.bin"], x=("-X", "flag=x,enabled=1"), stdout="1", unset=["MKN_WITH_BIN"]),
    sres(["-G", "mkn.link.rpathing"], stdout="from_settings"),
    dict(name="settings resolve header line", cwd=os.path.join(TEST, "settings_resolve"), args=[],
         home=HEADER_SETTINGS, ok=True, has=["-DSDK=/opt/sdk/v2 ", "-DPFLAG=p "], lacks=["v2/v2"]),
    # a directory: a known source type without a compiler is an error, hidden directories unread
    source(
        "dir",
        "c.yaml",
        ok=False,
        has=["Unable to handle sources in", "asm.S", "1 with types not in file list, of 2"],
        lacks=["hidden.S"],
    ),
    source("dir", "c_S.yaml", ok=True, has=["asm.S", "two.c"], lacks=["hidden.S"]),
    # a file named in src: without a compiler is an error
    source("named", "c.yaml", ok=False, has=["Unable to handle source:", "named.S"]),
    source("named", "c_S.yaml", ok=True, has=["named.S", "two.c"]),
    # files of no source type are skipped
    source("headers", "c.yaml", ok=True, has=["two.c"], lacks=["README"]),
    # C# is a known source type, csc builds it
    source("csharp", "c.yaml", ok=False, has=["Unable to handle sources in", "app.cs"]),
    # Fortran's upper case suffixes are known source types too
    source("fortran", "c.yaml", ok=False, has=["Unable to handle sources in", "kernel.F08"]),
    # Objective-C is a known source type only on Apple
    source("objc", "c.yaml", ok=not APPLE, has=["apple.m"] if APPLE else ["two.c"]),
    # src: as a map: paths, files, skip by file, directory and regex, before the type checks
    source("map_paths", "c.yaml", ok=True, has=["dir/two.c", "headers/two.c"], lacks=["asm.S"]),
    source("map_files", "c_S.yaml", ok=True, has=["named.S", "dir/two.c"]),
    source("map_skip_dir", "c.yaml", ok=True, has=["headers/two.c"], lacks=["dir/two.c", "asm.S"]),
    source("map_skip_regex", "c.yaml", ok=True, has=["dir/two.c"], lacks=["asm.S"]),
    source("map_skip_escaped", "c.yaml", ok=True, has=["dir/two.c"], lacks=["asm.S"]),
    # "<patterns>, [recurse], [args]": the args, commas and all, for each pattern's files
    source("args_files", "c_S.yaml", ok=True,
           has=["-DSRC_ARGS -Wl,--as-needed -MMD", "named.S", "dir/two.c"]),
    source("args_dir", "c_S.yaml", ok=True,
           has=["-DSRC_ARGS -Wl,--as-needed -MMD", "dir/asm.S", "dir/two.c"]),
    dict(  # the project file is read whole: a bad key in any profile refuses it
        name="source map_key c.yaml",
        cwd=os.path.join(TEST, "source", "key"),
        args=["build", "-R", "-p", "map_key", "-x", os.path.join(TEST, "source", "c.yaml")],
        ok=False,
        has=["profile[0].src: unexpected key path"],
        lacks=(),
        slashes=True,
    ),
    source("map_paths_file", "c.yaml", ok=False, has=["paths: not a directory: named.S"]),
    source("map_files_dir", "c.yaml", ok=False, has=["files: a directory", ": dir"]),
    source("map_paths_mixed", "c.yaml", ok=False, has=["paths: not a directory: named.S"]),
    source("map_files_mixed", "c.yaml", ok=False, has=["files: a directory", ": dir"]),
    source("map_skip_unused_path", "c_S.yaml", ok=False, has=["skip: no source under", "headers"]),
    source("map_skip_unused_regex", "c_S.yaml", ok=False, has=["skip: no source matches nope"]),
    source("map_skip_bad_regex", "c.yaml", ok=False, has=["skip: not a path, nor a regex: ("]),
    # C++ modules: a partition, waves within a profile, a dependent finding the built interfaces
    modules(["build", "run", "-dK", "-p", "app"], ok=True, has=["four=4 three=3"]),
    # a unit that does not compile, left out by src: skip:
    modules(["build", "-K", "-p", "skipped"], ok=True, lacks=["broken"]),
    modules(["build", "-K", "-p", "cycle"], ok=False, has=["an import cycle among"]),
    # incremental: an importer changed alone finds the profile's built interfaces
    modules(["build", "-K", "-p", "maths"], ok=True, before=[["build", "-K", "-p", "maths"]],
            edit=("maths/user.cpp", "twice(2)", "twice(2) + 0")),
    # incremental: an exported constant changed rebuilds its importers, of dependents too
    modules(["build", "run", "-dK", "-p", "app"], ok=True, has=["four=8 three=4"],
            before=[["build", "-dK", "-p", "app"]], edit=("maths/add.cppm", "one = 1", "one = 2")),
    # incremental: nothing changed, nothing compiled
    modules(["build", "-R", "-dK", "-p", "app"], ok=True, lacks=[" -c "],
            before=[["build", "-dK", "-p", "app"]]),
    # incremental: only what includes a changed header, a touched file is unchanged
    incremental(["build", "-R"], compiled=["src/a.cpp"], skipped=["src/b.cpp", "main.cpp"],
                edit=("src/value.hpp", "value = 1", "value = 2")),
    incremental(["build", "-R"], skipped=SOURCES, edit=("src/b.cpp", "2", "2")),
    # incremental: another command (flags) compiles again, as does incremental off
    incremental(["build", "-R", "-a", "-DX=1"], compiled=SOURCES),
    incremental(["build", "-R", "-X", "mkn.compile.incremental=false"], compiled=SOURCES),
    # incremental: a source gone takes its object with it
    incremental(["build", "run"], remove="src/b.cpp", ok=False, gone=["bin/build/obj/*b.cpp.o*"]),
    # pub_arg: a string always applies, a map keyed as if_arg for the declaring profile
    pub("base", ["-p", "static"], has=BASE_STATIC, lacks=["BASE_NOT_SHARED"]),
    # a dependent gets its dependency's public arguments, not its private ones
    pub("mid", has=BASE_STATIC + ["MID_PRIVATE", "MID_PUB"]),
    # passed on again: app depends on mid only
    pub("app", ["-p", "mid"], has=BASE_STATIC + ["MID_PUB"], lacks=["MID_PRIVATE"]),
    # two paths to base: its arguments once, a different argument containing one kept
    pub("app", ["-p", "diamond"], has=["MID_PUB", "WRAPPED=-DBASE_PUB"], once=BASE_STATIC),
    # an explicit mode: is not changed by -K
    pub("app", ["-p", "shared"], has=["BASE_PUB", "BASE_SHARED"], lacks=["BASE_NOT_STATIC"]),
    pub("app", ["-p", "shared", "-K"], has=["BASE_PUB", "BASE_SHARED"], lacks=["BASE_NOT_STATIC"]),
    # without a mode: the build decides
    pub("app", ["-p", "lib"], has=["LIB_SHARED"], lacks=["LIB_STATIC"]),
    pub("app", ["-p", "lib", "-K"], has=["LIB_STATIC"], lacks=["LIB_SHARED"]),
    # keys are checked as if_arg's
    pub("bad", ok=False, has=["malformed pub_arg key"]),
    # a project property over a built-in of the same name, -P over both, mkn.sys.os fixed
    prop(has=["-DPROP_OS=mine ", f"-DSYS_OS={OS} "], lacks=["WARNING"]),
    prop(["-P", "OS=cli"], has=["-DPROP_OS=cli ", f"-DSYS_OS={OS} "]),
    # -G prints the value alone on stdout
    dict(name="property -G OS", cwd=os.path.join(TEST, "property"), args=["-G", "OS"], ok=True,
         has=[], lacks=[], stdout="mine"),
    dict(name="property -G mkn.sys.os", cwd=os.path.join(TEST, "property"),
         args=["-G", "mkn.sys.os"], ok=True, has=[], lacks=[], stdout=OS),
    dict(name="property -P mkn.sys.os", cwd=os.path.join(TEST, "property"),
         args=["build", "-R", "-P", "mkn.sys.os=x"], ok=False, has=["cannot be set"], lacks=[]),
    dict(name="property fixed", cwd=os.path.join(TEST, "property_fixed"), args=["build", "-R"],
         ok=False, has=["'mkn.user.home' in", "cannot be set"], lacks=[]),
    dict(name="property -G unknown", cwd=os.path.join(TEST, "property"), args=["-G", "mkn.nope"],
         ok=True, has=[], lacks=[], stdout=""),
    # test: patterns, searched recursively from their directory: the file alone (the project's own
    #  directory), from ./, or under a directory; a file's whole name matched, never a directory's
    *[dict(name=f"test: pattern {p}", cwd=os.path.join(TEST, "test_regex"),
           args=["build", "-R", "-p", p], ok=True, has=has, lacks=lacks)
      for p, has, lacks in [
          ("here", ["test_one.cpp", "test_two.cpp", "test_three.cpp"], ["unrelated.cpp"]),
          ("dot", ["test_one.cpp", "test_two.cpp", "test_three.cpp"], ["unrelated.cpp"]),
          ("dir", ["test_three.cpp"], ["test_one.cpp", "test_two.cpp"]),
          ("pick", ["test_one.cpp", "test_two.cpp"],
           ["test_helper_one.cpp", "unrelated.cpp", "archived_test_one.cpp"])]],
    *[dict(name=f"test: {p}", cwd=os.path.join(TEST, "test_regex"), args=["build", "-R", "-p", p],
           ok=False, has=["test does not exist", f"test_none.{ext}"], lacks=[])
      for p, ext in [("missing", "cpp"), ("missing_unbuilt", "cp")]],
    dict(name="test: unmatched", cwd=os.path.join(TEST, "test_regex"),
         args=["build", "-R", "-p", "unmatched"], ok=True, has=[], lacks=["test does not exist"]),
    # a file's own name first, then a pattern: test(lit).cpp, not testlit.cpp that it matches
    dict(name="test: literal_parens", cwd=os.path.join(TEST, "test_regex"),
         args=["build", "-R", "-p", "literal_parens"], ok=True, has=["test(lit).cpp"],
         lacks=["testlit.cpp"]),
    # an existing directory by its name, (v1), then the file's pattern
    dict(name="test: literal_dir", cwd=os.path.join(TEST, "test_regex"),
         args=["build", "-R", "-p", "literal_dir"], ok=True, has=["outer/(v1)/test_one.cpp"],
         lacks=[], slashes=True),
    # "@" is the top level (-p @, dep[@], prebuilt keys' profile=@), never a profile's name
    dict(name="profile named @", cwd=os.path.join(TEST, "profile_at"), args=["build", "-R"], ok=False,
         has=['Profile may not be named "@"'], lacks=[]),
    # the same checkout as its default, a profile, its default again: each once
    dict(name="dep: profiles", cwd=os.path.join(TEST, "dep_profiles"), args=["tree"], ok=True,
         has=["b[named]"], lacks=[], once=["b[@]"]),
    # [profile] comes last: an error, not the rest dropped
    dict(name="dep: profile first", cwd=os.path.join(TEST, "dep_forms"),
         args=["build", "-R", "-p", "profile_first"], ok=False, has=["[profile] comes last"],
         lacks=[]),
    # walk: a profile's directories walked for mkn files without name:, each a project whose
    #  parent is the nearest mkn file above it: its parent's settings (the library's headers,
    #  public args and archive) as of the profile it is built against, its own tests, built after
    #  the parent's into the root's bin/@/<path>/<profile>/, from the root or -C. Not into a named
    #  project
    *[dict(name=f"walk: {' '.join(args)}", cwd=os.path.join(TEST, "walk"),
           args=["build", "-R", *args], ok=ok, has=has, lacks=lacks, slashes=True)
      for args, ok, has, lacks in [
          (["-p", "test"], True,
           ["test_root.cpp", "test_core.cpp", "test_bc.cpp", "test_leaf.cpp", "-DWALK_ROOT", "-DWALK_TST",
            "-DWALK_LIB_PUB", "-DWALK_PROP=root_tst", "-DWALK_NUM=root_tst_num", "walk/inc",
            "-DWALK_BASE=base_root ", "-DWALK_LEAF=base_root ",
            LIB_WALK, "walk/bin/@/tst/test/",
            "walk/bin/@/tst/numerics/test/"],
           ["test_gpu.cpp", "-DWALK_GPU", "test_inner.cpp", "_root_root"]),
          (["-C", "tst/numerics", "-p", "test"], True,
           ["test_bc.cpp", "-DWALK_ROOT", "-DWALK_TST", "-DWALK_NUM=root_tst_num", "-DWALK_LIB_PUB",
            "walk/inc", LIB_WALK, "walk/bin/@/tst/numerics/test/"],
           ["test_root.cpp", "test_core.cpp"]),
          (["-C", "tst", "-p", "test"], True,  # alone: not numerics, below it
           ["test_core.cpp", "-DWALK_ROOT", "-DWALK_PROP=root_tst"], ["test_bc.cpp", "test_root.cpp"]),
          (["-p", "test_gpu"], True,
           ["test_gpu.cpp", "test_bc.cpp", "-DWALK_GPU", "walk/bin/@/tst/test_gpu/"],
           ["test_core.cpp", "-DWALK_ROOT", "-DWALK_TST", "test_inner.cpp"]),
          (["-C", "tst", "-p", "unwalked"], True,  # not walked by it: built alone all the same
           ["test_core.cpp", "-DWALK_PROP=root_tst"], ["-DWALK_ROOT", "test_root.cpp"]),
          (["-C", "tst", "-p", "nosuch"], False, ["walked: profile not found: nosuch"], []),
          (["-p", "deep"], True, ["test_bc.cpp", "walk/bin/@/tst/numerics/deep/"],
           ["test_core.cpp", "test_leaf.cpp"]),
          (["-p", "missing"], False, ["walk: directory does not exist"], []),
          (["-C", "depcycle", "-p", "x"], False, ["walked: cycle at"], []),
          # the parent's libraries in their order, repeats too (static archives: A B A)
          (["-p", "repeats"], True,
           [("-lrep_a -lrep_b -lrep_a", "rep_a.lib rep_b.lib rep_a.lib"), "test_bc.cpp"], [])]],
    # a walked project's own lib: found through the settings' find:, from the root as with -C
    *[dict(name=f"walk: find: {' '.join(args)}", cwd=os.path.join(TEST, "walk"),
           args=["build", "-R", "-p", "found", *args], ok=True, has=["test_found.cpp", "-Ifinc"],
           lacks=[], settings="super: settings\nfind:\n  walkfound:\n    inc: " +
           os.path.join(TEST, "walk", "found", "finc").replace("\\", "/") + "\n")
      for args in ([], ["-C", "found"])],
    # relative find: lines from the walked project's directory; its walked child (child) inherits
    #  the includes found, as its parent resolves them before the child copies them
    *[dict(name=f"walk: find: relative {' '.join(args)}", cwd=os.path.join(TEST, "walk"),
           args=["build", "-R", "-p", "found", *args], ok=True,
           has=["test_found.cpp", *child], lacks=[],
           settings="super: settings\nfind:\n  walkfound:\n    inc: finc\n")
      for args, child in (([], ["test_child.cpp"]), (["-C", "found"], []))],
    # .mkn.yaml and .mkn.yml where there is no mkn.yaml or mkn.yml: a root, its walked project
    *[dict(name=f"walk: dot files {' '.join(args)}", cwd=os.path.join(TEST, "walk_dot"),
           args=["build", "-R", "-p", "test", *args], ok=True, has=["test_dot.cpp", "-DWALK_DOT"],
           lacks=[]) for args in ([], ["-C", "tst"])],
    # a dependency inside a walk parent's tree (walk/found/dep): the parent's relative find:
    #  resolved in the parent's directory, inherited
    #  and its dependents, which copied its public includes before
    *[dict(name=f"walk: find: a dependency's walk parent: {args[0]}",
           cwd=os.path.join(TEST, "walk_dep"), args=[*args, "-p", "test"], ok=True, has=has,
           lacks=[], slashes=True,
           settings="super: settings\nfind:\n  walkfound:\n    inc: finc\n")
      for args, has in ((["build", "-dR"], ["dep.cpp", "walk/found/finc"]),
                        (["inc"], ["walk/found/finc"]))],
    # a walk parent's finds wait for its libraries: a depends on b/w/d with the profile it walks
    #  b/w with, so the early pass reaches w[test] before the walk adds its dependency walkord's
    #  library; w's own compile still has walkord's include (finc)
    *[dict(name=f"walk: find: a walk parent's libraries first ({root})",
           cwd=os.path.join(TEST, "walk_order", root),
           args=["build", "-dR", "-p", "test"], ok=True, has=["w.cpp", "-Ifinc"], lacks=[],
           settings="super: settings\nfind:\n  walkord:\n    inc: finc\n")
      for root in ("a", "r")],  # r: the walk parent listed after its child
    # mkn.yaml beside .mkn.yaml: the root's directory has more than one mkn file, an error
    *[dict(name=f"two mkn files: {' '.join(args)}", cwd=cwd,
           args=["build", "-R", "-p", "test", *args], ok=False,
           has=["Too many configuration files"], lacks=[])
      for cwd, args in ((os.path.join(TEST, "two_mkn_files"), []),
                        (TEST, ["-C", "two_mkn_files"]))],
    # tree: the walked projects, the walk's top by its name, those below by their own part
    dict(name="walk: tree", cwd=os.path.join(TEST, "walk"), args=["tree", "-p", "test"], ok=True,
         has=["walked [test]:", " ~ walk.tst\n", " +  .marker\n", " ++  .leaf\n", " +  .numerics\n"],
         lacks=["inner"]),
]


def real(name, project, args, lines):
    """a real build and run of test/<project>, in a copy. args: commands (clean build run) then
    options: built first ("build"), then run alone, each of lines a whole line of the run's stdout
    (a build message cannot stand in for the program's output)"""
    options = args[next(i for i, a in enumerate(args) if a.startswith("-")):]
    return dict(name=name, cwd=os.path.join(TEST, project), args=["run", *options], ok=True,
                has=(), lacks=(), lines=lines, copy=True, build=["clean", "build", *options])


# a dependency b (depending on a: a's public argument and include reach the binary) in each of
#  its forms, then env:'s forms
CASES += [
    *[real(f"dep_forms {p}", "dep_forms", ["clean", "build", "run", "-dp", p, *extra], ["42"])
      for p, extra in [("maps", []), ("lines", []), ("if_maps", []), ("if_lines", []),
                       ("with", ["-w", "b&b"])]],
    real("env_forms", "env_forms", ["clean", "build", "run", "-p", "exe"],
         ["line_fromprop a=b map"]),
    # path: with a quoted directory holding a space (split wrong: "does not exist")
    real("paths", "paths", ["clean", "build", "run", "-p", "exe"], ["42"]),
    # inc: a quoted directory holding a space, as words and as "directory, public"
    *[real(f"paths {p}", "paths", ["clean", "build", "run", "-p", p], ["42"])
      for p in ("inc_words", "inc_csv")],
    dict(name="paths inc_csv_two", cwd=os.path.join(TEST, "paths"),
         args=["build", "-R", "-p", "inc_csv_two"], ok=False, has=["include invalid format"],
         lacks=[]),
    # a walked project's tests run in the named project's directory, from it or with -C cwd
    *[dict(name=f"walk: tests' directory {' '.join(args)}", cwd=os.path.join(TEST, "walk"),
           args=["build", "test", "-p", "cwd", *args], ok=True, has=(), lacks=(),
           lines=["walk top"], copy=True) for args in ([], ["-C", "cwd"])],
    # a dependency installed to "inst dir": linked from there
    real("install_space", "install_space", ["clean", "build", "run", "-dp", "exe"], ["42"]),
]


def installed(profile, settings=None):
    """test/installed_lib: lib/ built and installed to "inst dir" first (without the case's
    settings file: its path: is that directory), then lib: foo found there"""
    case = dict(real(f"installed_lib {profile}", "installed_lib",
                     ["clean", "build", "run", "-p", profile], ["42"]),
                before=[["clean", "build", "-C", "lib"]], before_settings=False)
    if settings:
        case["settings"] = settings
    return case


CASES += [installed("path")]
PATHS_SETTINGS_WIN = """inc: '.\\inc\\ dir'
path: '"lib dir\\nested\\" plain\\nested'
file:
- type: cpp:cxx:cc:c
  archiver: lib
  compiler: cl -DPATHS_SETTINGS
  linker: link
"""  # cl and link find MSVC's own headers and libraries through INCLUDE and LIB
if OS == "win":  # unquoted backslashes, and one closing a quoted path
    CASES += [
        real("paths win", "paths", ["clean", "build", "run", "-p", "win"], ["42"]),
        # the settings file's inc: and path: with backslashes, "\ " a space (as mkn writes it)
        dict(real("paths settings win", "paths", ["clean", "build", "run", "-p", "exe"], ["42"]),
             settings=PATHS_SETTINGS_WIN),
        installed("win"),
        source("win_files", "c_S.yaml", ok=True, has=["-DSRC_ARGS", "named.S", "dir/two.c"]),
        source("win_dir", "c_S.yaml", ok=True, has=["-DSRC_ARGS", "dir/asm.S", "dir/two.c"]),
        source("win_skip", "c.yaml", ok=True, has=["dir/two.c", "headers/two.c"],
               lacks=["asm.S"]),
        # a backslash in a dependency's local path: dep: lines, -w, sub:
        real("dep_forms win_lines", "dep_forms", ["clean", "build", "run", "-dp", "win_lines"],
             ["42"]),
        real("dep_forms win_with", "dep_forms",
             ["clean", "build", "run", "-dp", "with", "-w", "b&.\\b"], ["42"]),
        # nothing fetched: a lost backslash would fetch b to .b (dep: b&b builds it either way)
        dict(real("dep_forms win_sub", "dep_forms", ["clean", "build", "run", "-dp", "win_sub"],
                  ["42"]), gone=[".b"]),
        dict(name="test: win", cwd=os.path.join(TEST, "test_regex"),
             args=["build", "-R", "-p", "win"], ok=True, has=["test_three.cpp"], lacks=[]),
        dict(name="test: win_missing", cwd=os.path.join(TEST, "test_regex"),
             args=["build", "-R", "-p", "win_missing"], ok=False,
             has=["test does not exist", "test_none.cpp"], lacks=[]),
    ]
PATHS_SETTINGS = """inc: '"inc dir"'
path: '"lib dir" lib\\ dir'
file:
- type: cpp:cxx:cc
  archiver: ar -cr
  compiler: g++ -DPATHS_SETTINGS
  linker: g++
"""  # a settings file of its own: g++, not on Windows
INSTALLED_SETTINGS = """path: '"inst dir"'
file:
- type: cpp:cxx:cc
  archiver: ar -cr
  compiler: g++
  linker: g++
"""
if OS != "win":  # if_*: nix / bsd keyed; properties: -lm
    CASES += [
        real("if_keys", "if_keys", ["clean", "build", "run", "-p", "exe"], ["42"]),
        real("property_keys", "property_keys", ["clean", "build", "run", "-p", "exe"], ["42"]),
        real("arg_order", "arg_order", ["clean", "build", "run", "-p", "exe"], ["42"]),
        # the settings file's inc: and path:, quoted directories holding a space
        dict(real("paths settings", "paths", ["clean", "build", "run", "-p", "exe"], ["42"]),
             settings=PATHS_SETTINGS),
        installed("settings", INSTALLED_SETTINGS),
    ]


def run(mkn, case):
    """has/lacks/once look at stdout and stderr together; "stdout", when given, is all of stdout"""
    separate = "stdout" in case or "lines" in case  # lines: stdout's alone
    with tempfile.TemporaryDirectory() as home:
        cwd, args = case["cwd"], case["args"]
        if case.get("copy"):  # a real build: in a copy, so nothing is written under test/
            cwd = shutil.copytree(cwd, os.path.join(home, "a project"))
        if "settings" in case:
            # not "settings.yaml": super: settings names the default
            settings = os.path.join(home, "case.yaml")
            with open(settings, "w") as f:
                f.write(case["settings"])
            args = [*args, "-x", settings]
        env = None
        for b in case.get("before") or ():
            x = ["-x", settings] if "settings" in case and case.get("before_settings", True) else []
            pre = subprocess.run([mkn, *b, *x], cwd=cwd, capture_output=True, text=True)
            if pre.returncode:
                return [f"before {' '.join(b)}: exit {pre.returncode}"], pre.stdout + pre.stderr
        if build := case.get("build"):  # with the case's settings file
            x = ["-x", settings] if "settings" in case else []
            pre = subprocess.run([mkn, *build, *x], cwd=cwd, capture_output=True, text=True)
            if pre.returncode:
                return [f"{' '.join(build)}: exit {pre.returncode}"], pre.stdout + pre.stderr
        if edit := case.get("edit"):
            path = os.path.join(cwd, edit[0])
            with open(path) as f:
                text = f.read()
            with open(path, "w") as f:
                f.write(text.replace(edit[1], edit[2]))
            stamp = os.stat(path).st_mtime + 2  # newer than its object whatever the clock's step
            os.utime(path, (stamp, stamp))
        if remove := case.get("remove"):
            os.remove(os.path.join(cwd, remove))
        if case.get("unset"):
            env = {k: v for k, v in os.environ.items() if k not in case["unset"]}
        if "home" in case:  # a fresh HOME with this default settings file
            settings = os.path.join(home, ".maiken" if os.name != "nt" else "maiken")
            os.makedirs(settings)
            with open(os.path.join(settings, "settings.yaml"), "w") as f:
                f.write(case["home"])
            env = dict(env or os.environ, HOME=home)
        result = subprocess.run(
            [mkn] + args,
            cwd=cwd,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE if separate else subprocess.STDOUT,
            text=True,
            env=env,
        )
        left = [g for g in case.get("gone", ()) if glob.glob(os.path.join(cwd, g))]
    out = result.stdout + (result.stderr if separate else "")
    if case.get("slashes"):  # paths as "/" whatever the OS prints (Windows: "\\", "\\\\")
        out = out.replace("\\\\", "/").replace("\\", "/")
    errors = []
    whole = [line.strip() for line in result.stdout.splitlines()]
    errors += [f"no line {line!r}" for line in case.get("lines", ()) if line not in whole]
    if "stdout" in case and result.stdout.strip() != case["stdout"]:
        errors.append(f"stdout {result.stdout.strip()!r}, expected {case['stdout']!r}")
    if (result.returncode == 0) != case["ok"]:
        errors.append(f"exit {result.returncode}, expected {'0' if case['ok'] else 'failure'}")
    # a tuple: any one of its forms (a linker's: -lwalk or walk.lib)
    errors += [f"missing {s!r}" for s in case["has"]
               if not any(f in out for f in (s if isinstance(s, tuple) else (s,)))]
    errors += [f"unexpected '{s}'" for s in case["lacks"] if s in out]
    errors += [f"'{s}' {out.count(s)} times" for s in case.get("once", ()) if out.count(s) != 1]
    errors += [f"left: {g}" for g in left]
    ends = lambda src: re.search(rf"(?m)(^|[\s\"'/]){re.escape(src)}[\"']?\s*$", out)
    errors += [f"not compiled: {c}" for c in case.get("compiled", ()) if not ends(c)]
    errors += [f"compiled: {c}" for c in case.get("skipped", ()) if ends(c)]
    return errors, out


def main():
    if len(sys.argv) != 2:
        print(f"usage: {sys.argv[0]} <path to mkn>", file=sys.stderr)
        sys.exit(2)
    mkn = os.path.abspath(sys.argv[1])
    failed = 0
    skipped = 0
    for case in CASES:
        if case.get("skip"):
            skipped += 1
            print(f"SKIP {case['name']}: {case['skip']}")
            continue
        errors, out = run(mkn, case)
        if errors:
            failed += 1
            print(f"FAIL {case['name']}: {', '.join(errors)}\n{out}")
        else:
            print(f"PASS {case['name']}")
    ran = len(CASES) - skipped
    print(f"{ran - failed}/{ran} passed" + (f", {skipped} skipped" if skipped else ""))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
