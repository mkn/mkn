/**
Copyright (c) 2026, Philip Deegan.
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

    * Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above
copyright notice, this list of conditions and the following disclaimer
in the documentation and/or other materials provided with the
distribution.
    * Neither the name of Philip Deegan nor the names of its
contributors may be used to endorse or promote products derived from
this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include "maiken.hpp"  // IWYU pragma: keep
#include "mkn/kul/io.hpp"
#include "maiken/dist.hpp"  // IWYU pragma: keep
#include "mkn/kul/cpu.hpp"
#include "maiken/app.hpp"
#include "maiken/deps.hpp"
#include "maiken/defs.hpp"
#include "maiken/global.hpp"
#include "maiken/project.hpp"
#include "maiken/property.hpp"
#include "maiken/settings.hpp"
#include "maiken/source.hpp"
#include "mkn/kul/cli.hpp"
#include "mkn/kul/defs.hpp"
#include "mkn/kul/env.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/log.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/string.hpp"
#include "yaml-cpp/yaml.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <algorithm>
#include <exception>
#include <functional>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace maiken {
using namespace mkn::kul::cli;

namespace {
// "k1=v1,k2=v2" (-P, -X, -E), backslash escaping "," and "="
void each_override(std::string const& s, std::string const& what,
                   std::function<void(std::string const&, std::string const&)> const& f) {
  for (auto const& p : mkn::kul::String::ESC_SPLIT(s, ',')) {
    if (p.find("=") == std::string::npos) KEXIT(1, what + " override invalid, = missing");
    std::vector<std::string> ps = mkn::kul::String::ESC_SPLIT(p, '=');
    if (ps.size() > 2) KEXIT(1, what + " override invalid, escape extra \"=\"");
    f(ps[0], ps[1]);
  }
}
}  // namespace

class CLIHandler : public Constants {
 private:
  std::vector<mkn::kul::cli::Arg> argV{Arg('a', STR_ARG, ArgType::STRING),
                                       Arg('A', STR_ADD, ArgType::STRING),
                                       Arg('b', STR_BINC, ArgType::STRING),
                                       Arg('B', STR_BPATH, ArgType::STRING),
                                       Arg('C', STR_DIR, ArgType::STRING),
                                       Arg('d', STR_DEP, ArgType::MAYBE),
                                       Arg('D', STR_DUMP),
                                       Arg('R', STR_DRY_RUN),
                                       Arg('E', STR_ENV, ArgType::STRING),
                                       Arg('f', STR_FINC, ArgType::STRING),
                                       Arg('F', STR_FPATH, ArgType::STRING),
                                       Arg('g', STR_DEBUG, ArgType::MAYBE),
                                       Arg('G', STR_GET, ArgType::STRING),
                                       Arg('h', STR_HELP),
                                       Arg('i', STR_INSTALL, ArgType::STRING),
                                       Arg('j', STR_JARG, ArgType::STRING),
                                       Arg('K', STR_STATIC),
                                       Arg('l', STR_LINKER, ArgType::STRING),
                                       Arg('L', STR_ALINKER, ArgType::STRING),
                                       Arg('m', STR_MOD, ArgType::STRING),
                                       Arg('M', STR_MAIN, ArgType::STRING),
                                       Arg('N', STR_NAME, ArgType::STRING),
#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
                                       Arg('n', STR_NODES, ArgType::MAYBE),
#endif  // MKN_WITH_MKN_RAM) && MKN_WITH_IO_CEREAL
                                       Arg('o', STR_OUT, ArgType::STRING),
                                       Arg('O', STR_OPT, ArgType::MAYBE),
                                       Arg('q', STR_QUIET),
                                       Arg('p', STR_PROFILE, ArgType::STRING),
                                       Arg('P', STR_PROPERTY, ArgType::STRING),
                                       Arg('r', STR_RUN_ARG, ArgType::STRING),
                                       Arg('s', STR_SCM_STATUS),
                                       Arg('S', STR_SHARED),
                                       Arg('t', STR_THREADS, ArgType::MAYBE),
                                       Arg('T', STR_WITHOUT, ArgType::STRING),
                                       Arg('u', STR_SCM_UPDATE),
                                       Arg('U', STR_SCM_FUPDATE),
                                       Arg('v', STR_VERSION, 2),
                                       Arg('V', STR_VERBOSE, ArgType::MAYBE),
                                       Arg('w', STR_WITH, ArgType::STRING),
                                       Arg('W', STR_WARN, ArgType::MAYBE),
                                       Arg('x', STR_SETTINGS, ArgType::STRING),
                                       Arg('X', STR_SETTINGS_PROPERTY, ArgType::STRING)};
  std::vector<mkn::kul::cli::Cmd> cmdV{
      Cmd(STR_INIT),  Cmd(STR_INC),      Cmd(STR_SRC),
#if MKN_WITH_MKN_MOD
      Cmd(STR_MODS),
#endif  // MKN_WITH_MKN_MOD
      Cmd(STR_CLEAN), Cmd(STR_DEPS),     Cmd(STR_BUILD),   Cmd(STR_RUN),  Cmd(STR_COMPILE),
      Cmd(STR_LINK),  Cmd(STR_PROFILES), Cmd(STR_DBG),     Cmd(STR_PACK), Cmd(STR_INFO),
      Cmd(STR_TREE),  Cmd(STR_TEST),     Cmd(STR_MANIFEST)};

 public:
  std::vector<mkn::kul::cli::Arg> args() { return argV; }
  std::vector<mkn::kul::cli::Cmd> cmds() { return cmdV; }
};
}  // namespace maiken

// CREATE's steps that only read the command line and set maiken's globals (AppVars, Settings)
namespace maiken::cmdline {

void set_verbosity(mkn::kul::cli::Args const& args);  // -V
void version_exit(mkn::kul::cli::Args const& args);   // -v / -vv: print, exit
void load_settings(mkn::kul::cli::Args const& args);  // -X, -x, the settings chain
mkn::kul::File project_file(
    mkn::kul::cli::Args const& args);  // -C, else ./mkn.yaml; the working dir
// the project file's "#! <args>" line, when nothing but -C / -V is given
std::optional<std::vector<std::string>> first_line_args(mkn::kul::cli::Args const& args,
                                                        mkn::kul::File const& yml);
std::vector<std::string> selected_profiles(mkn::kul::cli::Args const& args,
                                           Project const& project);  // -p, "" for none
void apply_build_options(mkn::kul::cli::Args const& args,
                         std::size_t const profiles);     // -i -N -K -S -g -O -W -P -E ...
void apply_run_options(mkn::kul::cli::Args const& args);  // -a -r -l -L -t -j
void print_deps(std::vector<Application*> const& apps);   // each project's directory once, exit
#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
void ping_nodes(mkn::kul::cli::Args const& args,
                Application const& app);  // -n: the settings' dist: hosts
#endif

}  // namespace maiken::cmdline

std::vector<maiken::Application*> maiken::Application::CREATE(int16_t argc, char* argv[])
    KTHROW(mkn::kul::Exception) {
  using namespace mkn::kul::cli;
  CLIHandler cli;
  Args args(cli.cmds(), cli.args());
  try {
    args.process(argc, argv);
  } catch (mkn::kul::cli::Exception const& e) {
    KEXIT(1, e.what());
  }
  return CREATE(args);
}

std::optional<mkn::kul::File> find_mkn_file(mkn::kul::cli::Args const& args,
                                            std::string const& str_dir) {
  if (args.has(str_dir)) {
    mkn::kul::File f(args.get(str_dir));
    if (f) return f;
  }

  std::vector<std::string> const file_names{"mkn.yml", "mkn.yaml", ".mkn.yml", ".mkn.yaml"};
  std::unordered_map<std::string, mkn::kul::File> files;

  if (args.has(str_dir)) {
    mkn::kul::Dir d(args.get(str_dir));
    if (!d) KEXIT(1, "Invalid -C argument, no such item: " + args.get(str_dir));
    for (auto& file_name : file_names) {
      mkn::kul::File f(file_name, d.real());
      if (f) files.emplace(file_name, f);
    }
  } else {
    for (auto& file_name : file_names) {
      mkn::kul::File f(file_name);
      if (f) files.emplace(file_name, f);
    }
  }

  std::string file_list;
  for (auto& file_name : file_names) file_list += file_name + ", ";
  file_list.pop_back();
  file_list.pop_back();
  if (files.size() == 0) return std::nullopt;
  if (files.size() > 1)
    KEXIT(1, "Too many configuration files found, expects only one of: (" + file_list +
                 "). or use '-C $FILE'");
  return files.begin()->second;
}

std::string get_first_line_of(mkn::kul::File const& yml) {
  mkn::kul::io::Reader reader(yml.full());
  char const* c = reader.readLine();
  return c ? c : "";
}

std::string maiken::Application::VERSION() {
  std::stringstream ss, mod;
  ss << MKN_KUL_STR(MKN_VERSION) << " (" << MKN_KUL_STR(MKN_KUL_OS) << ") w/[";
  if (MKN_REMOTE_EXEC) mod << "exec,";
#if MKN_WITH_MKN_MOD
  mod << "mod,";
#endif  // MKN_WITH_MKN_MOD
#ifdef MKN_WITH_MKN_RAM
#if defined(MKN_WITH_IO_CEREAL)
  mod << "dist,";
#endif  // MKN_WITH_MKN_RAM && MKN_WITH_IO_CEREAL
  mod << "ram,";
#endif  // MKN_WITH_MKN_RAM
#ifdef MKN_WITH_GOOGLE_SPARSEHASH
  mod << "sparsehash,";
#endif  // MKN_WITH_GOOGLE_SPARSEHASH

  if (mod.str().size()) mod.seekp(-1, mod.cur);
  mod << "]";
  ss << mod.str();
  return ss.str();
}

std::string maiken::Application::BUILD_CONFIG() {
  std::stringstream ss;
  auto const kv = [&](std::string k, auto const& v) {
    mkn::kul::String::PAD(k, 34);
    ss << "  " << k << ": " << v << mkn::kul::os::EOL();
  };
  ss << "BUILD CONFIG" << mkn::kul::os::EOL();
#if defined(__clang__)
  kv("COMPILER", "clang " __clang_version__);
#elif defined(__GNUC__)
  kv("COMPILER", "gcc " __VERSION__);
#elif defined(_MSC_VER)
  kv("COMPILER", "msvc " MKN_KUL_STR(_MSC_FULL_VER));
#endif
  kv("__cplusplus", __cplusplus);
#ifdef MKN_LANG
  kv("MKN_LANG", MKN_KUL_STR(MKN_LANG));
#else
  kv("MKN_LANG", "en");
#endif  // MKN_LANG
#ifdef MKN_KUL_SHARED
  kv("MKN_KUL_SHARED", 1);
#else
  kv("MKN_KUL_SHARED", 0);
#endif  // MKN_KUL_SHARED
  kv("MKN_WITH_MKN_MOD", MKN_WITH_MKN_MOD);
#ifdef MKN_WITH_MKN_RAM
  kv("MKN_WITH_MKN_RAM", 1);
#else
  kv("MKN_WITH_MKN_RAM", 0);
#endif  // MKN_WITH_MKN_RAM
#ifdef MKN_WITH_IO_CEREAL
  kv("MKN_WITH_IO_CEREAL", 1);
#else
  kv("MKN_WITH_IO_CEREAL", 0);
#endif  // MKN_WITH_IO_CEREAL
#ifdef MKN_WITH_GOOGLE_SPARSEHASH
  kv("MKN_WITH_GOOGLE_SPARSEHASH", 1);
#else
  kv("MKN_WITH_GOOGLE_SPARSEHASH", 0);
#endif  // MKN_WITH_GOOGLE_SPARSEHASH
  kv("MKN_REMOTE_EXEC", MKN_REMOTE_EXEC);
  kv("MKN_REMOTE_REPO", MKN_REMOTE_REPO);
  kv("MKN_REMOTE_MOD", MKN_REMOTE_MOD);
  kv("MKN_REP_NAME_DOT", MKN_REP_NAME_DOT);
  kv("MKN_REP_VERS_DOT", MKN_REP_VERS_DOT);
  kv("MKN_GIT_WITH_RAM_DEFAULT_CO_ACTION", MKN_GIT_WITH_RAM_DEFAULT_CO_ACTION);
  kv("MKN_KUL_PROC_LOOP_NSLEEP", MKN_KUL_PROC_LOOP_NSLEEP);
  kv("mkn.bin.key", defaultBinKey());
  auto str = ss.str();
  while (!str.empty() && (str.back() == '\n' || str.back() == '\r')) str.pop_back();
  return str;
}

std::vector<maiken::Application*> maiken::Application::CREATE(mkn::kul::cli::Args const& args)
    KTHROW(mkn::kul::Exception) {
  using namespace mkn::kul::cli;

  cmdline::set_verbosity(args);
  if (args.has(STR_HELP)) {
    showHelp();
    KEXIT(0, "");
  }
  cmdline::version_exit(args);
  cmdline::load_settings(args);
  if (args.has(STR_INIT)) NewProject{};

  auto const yml = cmdline::project_file(args);
  if (auto lineArgs = cmdline::first_line_args(args, yml)) {
    std::vector<char*> lineV{const_cast<char*>(maiken::PROGRAM.c_str())};
    for (auto& arg : *lineArgs) lineV.push_back(&arg[0]);
    return CREATE(lineV.size(), &lineV[0]);
  }
  Project const& project(*Projects::INSTANCE().getOrCreate(yml));
  auto const profiles = cmdline::selected_profiles(args, project);
  cmdline::apply_build_options(args, profiles.size());

  std::vector<Application*> apps;
  // every selected profile is a root before any is set up: one that another depends on is set
  //  up as that dependency, and must already have the root's settings (e.g. -i)
  for (auto profile : profiles)
    Applications::INSTANCE().getOrCreateRoot(project, profile, /*setup = */ false);
  for (auto profile : profiles) {
    auto* app = Applications::INSTANCE().getOrCreateRoot(project, profile);
    auto& a = *app;
    a.ig = 0;
    a.ro = 1;
    apps.emplace_back(app);
    a.buildDepVec(AppVars::INSTANCE().dependencyString());
    a.addCLIArgs(args);
    a.findables();
  }

  // dependencies and modules with a walk parent: its finds too (roots and walked ones have them
  //  through findables()); then each one's dependencies' public includes and paths copied again,
  //  as setup copied them before these were found. Before the introspection commands,
  //  provisional (a walk parent's libraries complete only once the walk sets it up), and again,
  //  for good, after the walk
  auto const settle_finds = [](bool const provisional) {
    Applications::INSTANCE().for_each([&](Application& app) { app.inheritFinds(provisional); });
    Applications::INSTANCE().for_each([](Application& app) { app.populateMapsFromDependencies(); });
  };
  settle_finds(/*provisional=*/true);

  if (apps.size() == 1) {
    if (args.has(STR_PROFILES)) {
      apps[0]->showProfiles();
      KEXIT(0, "");
    }
    if (args.has(STR_INFO)) apps[0]->showConfig(1);
    if (args.has(STR_TREE)) apps[0]->showTree();
    if (args.has(STR_GET)) {
      // the value ${get} resolves to, as Properties::RESOLVE: -P, the project's, a built-in
      if (auto const pk = Properties::PROJECT_LOOKUP(*apps[0], args.get(STR_GET))) KOUT(NON) << *pk;
      KEXIT(0, "");
    }
  }

  cmdline::apply_run_options(args);
  if (args.has(STR_DEPS)) cmdline::print_deps(apps[0]->deps);
  if (args.has(STR_MODS)) cmdline::print_deps(apps[0]->modDeps);
  if (args.has(STR_INC)) {
    for (auto a : apps)
      for (auto const& p : a->includes()) KOUT(NON) << p.first;
    KEXIT(0, "");
  }
  if (args.has(STR_SRC)) {
    auto print_srcs = [](auto const* a) {
      for (auto const& p1 : a->sourceMap())
        for (auto const& p2 : p1.second)
          for (auto const& p3 : p2.second) KOUT(NON) << mkn::kul::File(p3.in).full();
    };
    for (auto a : apps) {
      print_srcs(a);
      for (auto const* app : a->dependencyWalk(Application::Walk::bottom_up)) print_srcs(app);
    }
    KEXIT(0, "");
  }
  if (args.has(STR_SCM_STATUS)) {
    for (auto a : apps) a->scmStatus(args.has(STR_DEP));
    KEXIT(0, "");
  }

  if (apps.size() == 1) {
    if (args.has(STR_ADD))
      for (auto const& s : mkn::kul::String::ESC_SPLIT(args.get(STR_ADD), ','))
        apps[0]->srcs.add(s, apps[0]);

    if (args.has(STR_MAIN)) apps[0]->main_ = Source(args.get(STR_MAIN));
    if (args.has(STR_OUT)) apps[0]->out = args.get(STR_OUT);
  }

#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
  if (AppVars::INSTANCE().nodes()) cmdline::ping_nodes(args, *apps[0]);
#endif
  // walk: the projects below the roots' walk: directories, built after them with the same
  //  commands. A walked root (-C <dir>) is built alone
  std::vector<Application*> tops;
  for (auto* app : apps)
    if (!app->wp) tops.push_back(app);
  auto const walked = Application::WALKED(tops);
  for (auto* child : walked) {
    child->ig = 0;
    child->buildDepVec(AppVars::INSTANCE().dependencyString());
    child->addCLIArgs(args);  // its own dependencies too; what it inherited has them
    apps.emplace_back(child);
  }
  // every walked project's libraries first: a walk child listed before its walk parent finds
  //  through the parent, whose finds are final once found
  for (auto* child : walked)
    child->findables();  // its own lib: too, as when built alone (-C); its parents' first
  settle_finds(/*provisional=*/false);  // with what the walk set up
  return apps;
}

void maiken::cmdline::set_verbosity(mkn::kul::cli::Args const& args) {
  if (args.has(Constants::STR_VERBOSE)) {
    try {
      uint16_t level = mkn::kul::log::mode::INF;
      if (args.get(Constants::STR_VERBOSE).size())
        level = mkn::kul::String::UINT16(args.get(Constants::STR_VERBOSE));
      if (level > mkn::kul::log::mode::TRC) KEXIT(1, "-V argument is invalid");
      mkn::kul::LogMan::INSTANCE().setMode(static_cast<mkn::kul::log::mode>(level));
    } catch (mkn::kul::StringException const& e) {
      KEXIT(1, "-V argument is invalid");
    }
  }
}

void maiken::cmdline::version_exit(mkn::kul::cli::Args const& args) {
  if (args.has(Constants::STR_VERSION)) {
    KOUT(NON) << Application::VERSION();
    if (args.count(Constants::STR_VERSION) > 1) {
      KOUT(NON) << Application::BUILD_CONFIG();
      try {  // a settings property: mkn.bin.key, settings that fail to load are not -vv's problem
        Settings::writeDefault();
        if (args.has(Constants::STR_SETTINGS)) Settings::SET(args.get(Constants::STR_SETTINGS));
        AppVars::POST_CONSTRUCT();
        if (auto const& key = AppVars::INSTANCE().properkeys().at("mkn.bin.key");
            key != defaultBinKey()) {
          std::string k = "mkn.bin.key (settings)";
          mkn::kul::String::PAD(k, 34);
          KOUT(NON) << "  " << k << ": " << key;
        }
      } catch (...) {
      }
    }
    KEXIT(0, "");
  }
}

void maiken::cmdline::load_settings(mkn::kul::cli::Args const& args) {
  // -X before the settings load: their properties, and the env: and paths using them, see it
  if (args.has(Constants::STR_SETTINGS_PROPERTY))
    each_override(args.get(Constants::STR_SETTINGS_PROPERTY), "settings property",
                  [](auto const& k, auto const& v) {
                    Properties::NOT_FIXED(k, "-X");
                    AppVars::INSTANCE().settingsProperty(k, v);
                  });

  Settings::writeDefault();
  if (args.has(Constants::STR_SETTINGS)) Settings::SET(args.get(Constants::STR_SETTINGS));
  Settings::INSTANCE();  // or initialize default

  AppVars::INSTANCE().quiet(args.has(Constants::STR_QUIET));

  AppVars::POST_CONSTRUCT();
  Settings::POST_CONSTRUCT();
}

auto maiken::cmdline::project_file(mkn::kul::cli::Args const& args) -> mkn::kul::File {
  std::optional<mkn::kul::File> yml_opt = find_mkn_file(args, Constants::STR_DIR);
  if (!yml_opt) {
    KOUT(NON) << "No mkn.yml file found, run 'mkn -h' or 'mkn init'";
    KEXIT(0, "");
  }

  auto& yml = *yml_opt;
  mkn::kul::env::CWD(yml.dir());
  return yml;
}

auto maiken::cmdline::first_line_args(mkn::kul::cli::Args const& args, mkn::kul::File const& yml)
    -> std::optional<std::vector<std::string>> {
  // the mkn file's first line "#! <args>" runs when no args are given but -C (which project) and
  //  -V (how much to log, already set)
  if (args.size() ==
      std::size_t{args.has(Constants::STR_DIR)} + std::size_t{args.has(Constants::STR_VERBOSE)}) {
    std::string const s = get_first_line_of(yml);
    if (s.size() > 3 && s.substr(0, 3) == "#! ")
      if (std::string const line(s.substr(3)); !line.empty()) return mkn::kul::cli::asArgs(line);
  }
  return std::nullopt;
}

auto maiken::cmdline::selected_profiles(mkn::kul::cli::Args const& args, Project const& project)
    -> std::vector<std::string> {
  std::vector<std::string> profiles;
  if (args.has(Constants::STR_PROFILE)) {
    for (auto profile : mkn::kul::String::SPLIT(args.get(Constants::STR_PROFILE), ",")) {
      bool f = 0;
      if (profile == "@") {
        profiles.emplace_back("");
        continue;
      }
      bool wildcard = profile.rfind("*") == profile.size() - 1;
      for (auto const& n : project.schema().profile) {
        std::string const& yProfile = n.name;
        if (wildcard && yProfile.find(profile.substr(0, profile.rfind("*"))) == 0) {
          profiles.emplace_back(yProfile);
          f = 1;
        } else if (!f)
          f = yProfile == profile;

        if (f && !wildcard) break;
      }

      if (!f && project.parentDir().empty()) KEXIT(1, "profile does not exist: ", profile);
      // walked: a profile it lacks is its parent's (Application)
      if (!wildcard) profiles.emplace_back(profile);
    }
  }
  if (profiles.empty()) profiles.emplace_back("");
  return profiles;
}

void maiken::cmdline::apply_build_options(mkn::kul::cli::Args const& args,
                                          std::size_t const profiles) {
  // before the root applications are made: their setup uses them
  //  -i: every selected profile installs there, -N: one build directory, so one profile
  if (args.has(Constants::STR_INSTALL))
    AppVars::INSTANCE().installOverride(args.get(Constants::STR_INSTALL));
  if (args.has(Constants::STR_NAME)) {
    if (profiles > 1) KEXIT(1, "-N/--name needs a single profile");
    AppVars::INSTANCE().nameOverride(args.get(Constants::STR_NAME));
  }

  if (args.has(Constants::STR_DUMP)) AppVars::INSTANCE().dump(true);
  if (args.has(Constants::STR_DRY_RUN)) AppVars::INSTANCE().dryRun(true);
  if (args.has(Constants::STR_SHARED)) AppVars::INSTANCE().shar(true);
  if (args.has(Constants::STR_STATIC)) AppVars::INSTANCE().stat(true);
  if (AppVars::INSTANCE().shar() && AppVars::INSTANCE().stat())
    KEXIT(1, "Cannot specify shared and static simultaneously");
  if (args.has(Constants::STR_SCM_FUPDATE)) AppVars::INSTANCE().fupdate(true);
  if (args.has(Constants::STR_SCM_UPDATE)) AppVars::INSTANCE().update(true);
  if (args.has(Constants::STR_DEP))
    AppVars::INSTANCE().dependencyLevel((std::numeric_limits<int16_t>::max)());

#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
  if (args.has(Constants::STR_NODES)) {
    try {
      AppVars::INSTANCE().nodes((std::numeric_limits<int16_t>::max)());
      if (args.get(Constants::STR_NODES).size())
        AppVars::INSTANCE().nodes(mkn::kul::String::UINT16(args.get(Constants::STR_NODES)));
    } catch (mkn::kul::StringException const& e) {
      KEXIT(1, "-n argument is invalid");
    } catch (mkn::kul::Exception const& e) {
      KEXIT(1, e.stack());
    }
  }
#endif  // MKN_WITH_MKN_RAM) && MKN_WITH_IO_CEREAL

  {
    auto getSet = [args](std::string const& a, std::string const& e, uint16_t const& default_value,
                         std::function<void(uint16_t const&)> const& func) {
      if (args.has(a)) try {
          if (args.get(a).size()) {
            auto val(mkn::kul::String::UINT16(args.get(a)));
            if (val > 9) KEXIT(1, e, " argument is invalid");
            func(val);
          } else
            func(default_value);
        } catch (mkn::kul::StringException const& e) {
          KEXIT(1, "", e, " argument is invalid");
        } catch (mkn::kul::Exception const& e) {
          KEXIT(1, e.stack());
        }
    };

    getSet(Constants::STR_DEBUG, "-g", 9,
           std::bind((void (AppVars::*)(uint16_t const&))&AppVars::debug,
                     std::ref(AppVars::INSTANCE()), std::placeholders::_1));
    getSet(Constants::STR_OPT, "-O", 9,
           std::bind((void (AppVars::*)(uint16_t const&))&AppVars::optimise,
                     std::ref(AppVars::INSTANCE()), std::placeholders::_1));
    getSet(Constants::STR_WARN, "-W", 8,
           std::bind((void (AppVars::*)(uint16_t const&))&AppVars::warn,
                     std::ref(AppVars::INSTANCE()), std::placeholders::_1));
  }
  {
    // -P: a project's properties; maiken's own settings file properties are -X
    if (args.has(Constants::STR_PROPERTY))
      each_override(args.get(Constants::STR_PROPERTY), "property",
                    [](auto const& k, auto const& v) {
                      if (Properties::SETTINGS_KEY(k))
                        KEXIT(1, "-P " + k + ": a settings file property, use -X " + k + "=" + v);
                      Properties::NOT_FIXED(k, "-P");
                      AppVars::INSTANCE().cliProperkey(k, v);
                    });
    if (args.has(Constants::STR_ENV))
      each_override(
          args.get(Constants::STR_ENV), "environment",
          std::bind((void (AppVars::*)(std::string const&, std::string const&))&AppVars::envVar,
                    std::ref(AppVars::INSTANCE()), std::placeholders::_1, std::placeholders::_2));
  }

  std::vector<std::string> cmds = {{Constants::STR_CLEAN, Constants::STR_BUILD,
                                    Constants::STR_COMPILE, Constants::STR_LINK, Constants::STR_RUN,
                                    Constants::STR_TEST, Constants::STR_DBG, Constants::STR_PACK,
                                    Constants::STR_MANIFEST}};
  for (auto const& cmd : cmds)
    if (args.has(cmd)) AppVars::INSTANCE().command(cmd);

  if (args.has(Constants::STR_WITH)) AppVars::INSTANCE().with(args.get(Constants::STR_WITH));
  if (args.has(Constants::STR_MOD)) AppVars::INSTANCE().mods(args.get(Constants::STR_MOD));

  if (args.has(Constants::STR_WITHOUT)) {
    AppVars::INSTANCE().without(args.get(Constants::STR_WITHOUT));
    mkn::kul::hash::set::String wop;
    try {
      deps::parse_dependency_string(AppVars::INSTANCE().without(), wop);
    } catch (mkn::kul::Exception const& e) {
      KEXIT(1, MKN_ERR_INVALID_WITHOUT_CLI);
    }
    AppVars::INSTANCE().withoutParsed(wop);
  }

  AppVars::INSTANCE().dependencyString(args.has(Constants::STR_DEP) ? args.get(Constants::STR_DEP)
                                                                    : "");
}

void maiken::cmdline::apply_run_options(mkn::kul::cli::Args const& args) {
  if (args.has(Constants::STR_ARG)) AppVars::INSTANCE().args(args.get(Constants::STR_ARG));
  if (args.has(Constants::STR_RUN_ARG))
    AppVars::INSTANCE().runArgs(args.get(Constants::STR_RUN_ARG));
  AppVars::INSTANCE().runArgs(AppVars::INSTANCE().runArgs() + " " + args.rest());
  if (args.has(Constants::STR_LINKER)) AppVars::INSTANCE().linker(args.get(Constants::STR_LINKER));
  if (args.has(Constants::STR_ALINKER))
    AppVars::INSTANCE().allinker(args.get(Constants::STR_ALINKER));
  if (args.has(Constants::STR_THREADS)) {
    try {
      AppVars::INSTANCE().threads(mkn::kul::cpu::threads());
      if (args.get(Constants::STR_THREADS).size())
        AppVars::INSTANCE().threads(mkn::kul::String::UINT16(args.get(Constants::STR_THREADS)));
    } catch (mkn::kul::StringException const& e) {
      KEXIT(1, "-t argument is invalid");
    } catch (mkn::kul::Exception const& e) {
      KEXIT(1, e.stack());
    }
  }
  if (mkn::kul::env::EXISTS("MKN_COMPILE_THREADS")) {
    try {
      AppVars::INSTANCE().threads(
          mkn::kul::String::UINT16(mkn::kul::env::GET("MKN_COMPILE_THREADS")));
    } catch (mkn::kul::StringException const& e) {
      KEXIT(1, "MKN_COMPILE_THREADS is invalid");
    } catch (mkn::kul::Exception const& e) {
      KEXIT(1, e.stack());
    }
  }
  if (AppVars::INSTANCE().dryRun()) AppVars::INSTANCE().threads(1);  // pointless
  if (args.has(Constants::STR_JARG)) {
    try {
      auto const types = mkn::kul::dao::read<mkn::kul::dao::entries<std::string>>(
          YAML::Load(args.get(Constants::STR_JARG)), "-j");
      for (auto const& [keys, value] : types)
        for (auto const& s : mkn::kul::String::SPLIT(keys, ':'))
          AppVars::INSTANCE().jargs(s, value);
    } catch (std::exception const& e) {
      KEXIT(1, "JSON args failed to parse");
    }
  }
}

void maiken::cmdline::print_deps(std::vector<Application*> const& vec) {
  std::vector<Application const*> v;
  for (auto app = vec.rbegin(); app != vec.rend(); ++app) {
    std::string const& s((*app)->project().dir().real());
    auto it = std::find_if(v.begin(), v.end(),
                           [&s](Application const* a) { return a->project().dir().real() == s; });
    if (it == v.end()) v.push_back(*app);
  }
  for (auto* app : v) KOUT(NON) << app->project().dir();
  KEXIT(0, "");
}

#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
void maiken::cmdline::ping_nodes(mkn::kul::cli::Args const& args, Application const& app) {
  maiken::dist::RemoteCommandManager::INST().build_hosts(Settings::INSTANCE());
  auto& hosts(maiken::dist::RemoteCommandManager::INST().hosts());
  if (hosts.empty()) KEXCEPTION("Settings file has no hosts configured");
  size_t threads =
      (hosts.size() < AppVars::INSTANCE().nodes()) ? hosts.size() : AppVars::INSTANCE().nodes();
  // ping nodes and set active
  auto ping = [&](maiken::dist::Host const& host) {
    auto post = std::make_unique<maiken::dist::Post>(
        maiken::dist::RemoteCommandManager::INST().build_setup_query(app, args));
    post->send(host);
    int status = 0;
    std::string message;
    try {  // the body as sent: up to a NUL the transport may leave after it; a map with an
           //  integer status, 0 the only acceptance
      auto const reply = YAML::Load(post->body().substr(0, post->body().find('\0')));
      if (!reply.IsMap() || !reply["status"]) throw std::runtime_error("no status");
      status = reply["status"].as<int>();
      if (reply["message"]) message = reply["message"].as<std::string>();
    } catch (std::exception const&) {
      KEXIT(1, "node ", host.host(), " sent an unreadable reply:\n", post->body());
    }
    if (status) KEXIT(1, "node ", host.host(), " refused the build: ", message);
  };
  mkn::kul::ThreadPool<> ctp(threads);
  std::exception_ptr exp;
  auto pingex = [&](mkn::kul::Exception const& e) {
    ctp.stop();
    throw e;
  };
  for (size_t i = 0; i < threads; i++) ctp.async(std::bind(ping, std::ref(hosts[i])), pingex);
  ctp.finish().join();
  ctp.rethrow();
}
#endif
