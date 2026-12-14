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
#ifndef MAIKEN_APP_HPP
#define MAIKEN_APP_HPP

#include "maiken/defs.hpp"
#include "maiken/compiler.hpp"
// #include "maiken/compiler/compilers.hpp"
#include "maiken/context.hpp"
// #include "maiken/except.hpp"
#include "maiken/global.hpp"
#include "maiken/parsed.hpp"
#include "maiken/project.hpp"
#include "maiken/source.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/all.hpp"
#include "mkn/kul/cli.hpp"
#include "mkn/kul/scm.hpp"
#include "mkn/kul/defs.hpp"
#include "mkn/kul/env.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/generator.hpp"
#include "mkn/kul/map.hpp"

namespace mkn {
namespace kul {
class SCM;
namespace cli {
class Args;
}  // namespace cli
namespace env {
class Var;
}  // namespace env
}  // namespace kul
}  // namespace mkn
// #include "mkn/kul/log.hpp"
// #include "mkn/kul/proc.hpp"
// #include "mkn/kul/threads.hpp"

#ifndef MKN_WITH_MKN_MOD
#define MKN_WITH_MKN_MOD 0
#endif

#if MKN_WITH_MKN_MOD
#include "mkn/mod/def.hpp"
#endif  // MKN_WITH_MKN_MOD

#include <cstdint>
#include <filesystem>
#include <queue>
#include <optional>
#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace maiken {

class Application;

#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
namespace dist {
class CompileRequest;
}  //  end namespace dist
#endif  //  MKN_WITH_MKN_RAM  &&         MKN_WITH_IO_CEREAL

static std::string PROGRAM = "";

class Module;
class ModuleLoader;
class ThreadingCompiler;
class Applications;
class CompilerPrinter;
class Processor;

class MKN_KUL_PUBLISH Application : public Constants {
  using This = Application;
  friend class Applications;
  friend class CompilerPrinter;
  friend class Executioner;
  friend class ThreadingCompiler;
  friend class Project;
  friend class Processor;

 public:
  using SourceMap = mkn::kul::hash::map::S2T<mkn::kul::hash::map::S2T<std::vector<maiken::Source>>>;

#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
  friend class dist::CompileRequest;
#endif  //  MKN_WITH_MKN_RAM  &&         MKN_WITH_IO_CEREAL

 public:
  static void showOutput(CompilerProcessCapture const& cpc);

 protected:
  void buildExecutable(mkn::kul::hash::set::String const& objects) KTHROW(mkn::kul::Exception);
  CompilerProcessCapture buildLibrary(mkn::kul::hash::set::String const& objects)
      KTHROW(mkn::kul::Exception);
  void buildTest(mkn::kul::hash::set::String const& objects) KTHROW(mkn::kul::Exception);
  void checkErrors(CompilerProcessCapture const& cpc) KTHROW(mkn::kul::Exception);

  void populateMaps(schema::Keys const& keys, YAML::Node const& node) KTHROW(mkn::kul::Exception);

  void preSetupValidation() KTHROW(Exception);
  void postSetupValidation() KTHROW(Exception);
  This& resolveProperties() KTHROW(Exception);
  void resolveLang() KTHROW(Exception);

  void compile(mkn::kul::hash::set::String& objects) KTHROW(mkn::kul::Exception);
  void compile(std::vector<std::pair<maiken::Source, std::string>>& src_objs,
               mkn::kul::hash::set::String& objects) KTHROW(mkn::kul::Exception);
  void compile(std::queue<std::pair<maiken::Source, std::string>>& src_objs,
               mkn::kul::hash::set::String& objects) KTHROW(mkn::kul::Exception);
  void build() KTHROW(mkn::kul::Exception);
  void pack() KTHROW(mkn::kul::Exception);
  void findObjects(mkn::kul::hash::set::String& objects) const;
  void link(mkn::kul::hash::set::String const& objects) KTHROW(mkn::kul::Exception);
  void run(bool dbg);
  void test();

  void scmStatus(bool const& deps = false) KTHROW(mkn::kul::scm::Exception);
  void scmUpdate(bool const& f) KTHROW(mkn::kul::scm::Exception);
  void scmUpdate(bool const& f, mkn::kul::SCM const* scm, std::string const& repo)
      KTHROW(mkn::kul::scm::Exception);

  void setup() KTHROW(mkn::kul::Exception);
  // setup's steps, in its order
  void setupScm() KTHROW(mkn::kul::Exception);
  void setupBuildDir();
#if MKN_WITH_MKN_MOD
  void resolveModules() KTHROW(mkn::kul::Exception);
#endif
  void resolveDependencies() KTHROW(mkn::kul::Exception);
  void addSettingsPaths() KTHROW(mkn::kul::Exception);
  void resolveFileTypes() KTHROW(mkn::kul::Exception);
  void resolveTargets() KTHROW(mkn::kul::Exception);
  void resolveInstall() KTHROW(mkn::kul::Exception);
  void applyConditionals() KTHROW(mkn::kul::Exception);
  void resolveTests();
  void setSuper();
  // walk: a walked project's parent (a mkn file above it), see src/maiken/walk.cpp
  void setWalkParent();
  void updateWalkParents(bool const& f);  // -u / -U: the parents' checkouts, top first
  void inheritWalkParent();
  std::vector<std::string> walkDirs() const;  // the profile chain's walk: directories, real paths
  Application const& walkTop() const;         // the first named project up the walked parents
  static std::vector<Application*> WALKED(std::vector<Application*> const& roots);
  static std::string OWN_PROFILE(Project const& proj, std::string const& profile);
  void showConfig(bool force = 0);
  void showTree() const;
  void showWalk() const;  // tree: the walked projects, or a walked one's parents
  void cyclicCheck(std::vector<std::pair<std::string, std::string>> const& apps) const
      KTHROW(mkn::kul::Exception);
  void showProfiles();

  void buildDepVec(std::string const& depVal);
  void buildDepVecRec(std::unordered_map<uint16_t, std::vector<Application*>>& dePs, int16_t ig,
                      int16_t i, mkn::kul::hash::set::String const& inc);

  void populateMapsFromDependencies() KTHROW(mkn::kul::Exception);

  // specs' applications into vec (a dependency's parent is this unless with), self's profiles
  //  of this project too, each set up
  void popDepOrMod(std::vector<schema::Mod> const& specs, std::vector<Application*>& vec,
                   bool module, bool with = 0, std::optional<std::string> const& self = {})
      KTHROW(mkn::kul::Exception);

  mkn::kul::hash::set::String inactiveMains() const;

  void addCLIArgs(mkn::kul::cli::Args const& args);
  // provisional: resolved and added but not marked done, as a walk parent's libraries may not be
  //  complete yet (before the walk sets it up); the last call, not provisional, marks it
  void findables(bool provisional = false);
  void inheritFinds(bool provisional = false);

  // src: as a map: paths (directories), files, skip (paths or regexes the sources leave out)
  void addSourceMap(YAML::Node const& n) KTHROW(mkn::kul::Exception);
  void addMainLine(std::string const& o) KTHROW(mkn::kul::Exception);

  void modInit(Application const* const other, YAML::Node const& modArg) {
    modIArgs.emplace(std::make_pair(other, modArg));
  }
  YAML::Node modInit(Application const* const other) const {
    if (modIArgs.count(other)) return (*modIArgs.find(other)).second;
    return YAML::Node();
  }

  void modCompile(Application const* const other, YAML::Node const& modArg) {
    modCArgs.emplace(std::make_pair(other, modArg));
  }
  YAML::Node modCompile(Application const* const other) const {
    if (modCArgs.count(other)) return (*modCArgs.find(other)).second;
    return YAML::Node();
  }

  void modLink(Application const* const other, YAML::Node const& modArg) {
    modLArgs.emplace(std::make_pair(other, modArg));
  }
  YAML::Node modLink(Application const* const other) const {
    if (modLArgs.count(other)) return (*modLArgs.find(other)).second;
    return YAML::Node();
  }

  void modTest(Application const* const other, YAML::Node const& modArg) {
    modTArgs.emplace(std::make_pair(other, modArg));
  }
  YAML::Node modTest(Application const* const other) const {
    if (modTArgs.count(other)) return (*modTArgs.find(other)).second;
    return YAML::Node();
  }

  void modPack(Application const* const other, YAML::Node const& modArg) {
    modPArgs.emplace(std::make_pair(other, modArg));
  }
  YAML::Node modPack(Application const* const other) const {
    if (modPArgs.count(other)) return (*modPArgs.find(other)).second;
    return YAML::Node();
  }

  void addRDep(Application* app) {
    if (std::find(rdeps.begin(), rdeps.end(), app) == rdeps.end()) rdeps.push_back(app);
  }

  bool is_build_required();
  bool is_build_stale();
  // a dependency named in the settings' bin: map: its prebuilt binaries in place, see prebuilt.cpp
  bool usePrebuilt();
  bool wantsPrebuilt() const;
  bool fetchPrebuilt(std::string const& tag, bool remember);
  // the manifest command: this build's libraries into .mkn/manifest/ and its mkn.manifest.yml
  void manifest() KTHROW(mkn::kul::Exception);
  void buildDirectory(std::filesystem::path const& dir);

  static void showHelp();

 public:
  Application(maiken::Project const& proj, std::string const& profile = "");
  Application(Application const& a) = delete;
  Application(Application const&& a) = delete;
  Application& operator=(Application const& a) = delete;
  virtual ~Application();

  auto& main() const { return main_; }
  virtual void process() KTHROW(mkn::kul::Exception);
  mkn::kul::Dir const& buildDir() const { return bd; }
  std::string const& binary() const { return bin; }
  std::string const& profile() const { return p; }
  // the profile's own node, then each in-file parent's (parent:, resolved here) to the last; no
  //  profile: the file's root first
  mkn::kul::Generator<YAML::Node> profileNodes() const;
  // as profileNodes, the profiles as read (schema.hpp): the file's root as its shared Keys
  mkn::kul::Generator<schema::Keys const*> profileKeys() const;
  maiken::Project const& project() const { return proj; }
  std::vector<Application*> const& dependencies() const { return deps; }
  // the dependencies, each once: their own first (build order) or this one's first. Direct ones
  //  only until buildDepVec, every one after (DepGrapher)
  enum class Walk { bottom_up, top_down };
  mkn::kul::Generator<Application*> dependencyWalk(Walk const walk) const;
  std::vector<Application*> const& revendencies() const { return rdeps; }
  std::vector<Application*> const& moduleDependencies() const { return modDeps; }
  std::vector<std::shared_ptr<ModuleLoader>> const& modules() const { return mods; }
  mkn::kul::hash::map::S2T<mkn::kul::hash::map::S2S> const& files() const { return fs; }
  std::vector<std::string> const& testFiles() const { return tests.values(); }
  std::vector<std::string> const& libraries() const { return libs.values(); }
  // libraries() with those of dependencies that -l can't find by name (non-default
  // lib_prefix/lib_ext, e.g. python extension modules) as paths, for gcc-like linkers.
  std::vector<std::string> linkLibraries() const;
  std::vector<std::pair<Source, bool>> const& sources() const { return srcs.values(); }
  std::vector<std::pair<std::string, bool>> const& includes() const { return incs.values(); }
  std::vector<std::string> const& libraryPaths() const { return paths.values(); }
  mkn::kul::hash::map::S2S const& properties() const { return ps; }
  mkn::kul::hash::map::S2T<mkn::kul::hash::set::String> const& arguments() const { return args; }

  auto& mode() const { return m; }
  void mode(compiler::Mode mode) { m = mode; }

  std::vector<mkn::kul::env::Var>& envVars() { return evs; }
  std::vector<mkn::kul::env::Var> const& envVars() const { return evs; }

  // PATH/LD_LIBRARY_PATH (+ DYLD_LIBRARY_PATH on macOS) prepends built from
  // libraryPaths(), needed for anything that has to find this app's
  // dependency shared libs at runtime - running/testing a binary (Runner::RUN)
  // or loading a build-time module (ModuleLoader).
  std::vector<mkn::kul::env::Var> requiredEnv() const;

  void add_compile_arg(std::string const& arg) { compile_args.emplace_back(arg); }
  std::vector<std::string> const& compileArgs() const { return compile_args; }

  // this project's compile arguments, then its dependencies' public ones (pub_arg)
  std::string compileArg() const;
  mkn::kul::hash::map::S2S compilerArgs() const;
  // this project's own pub_arg units, as written: a line, or an if_arg style value with its option
  //  operands. Its dependents read them through dependencies(), which DepGrapher makes every
  //  application they depend on, directly or not, once
  std::vector<std::string> const& publicArgs() const { return pubArgs; }
  mkn::kul::hash::map::S2T<std::vector<std::string>> const& publicCompilerArgs() const {
    return cPubArgs;
  }
  void addPublicArg(std::string const& unit) {
    if (std::find(pubArgs.begin(), pubArgs.end(), unit) != pubArgs.end()) return;
    pubArgs.emplace_back(unit);
    arg += unit;
  }
  void addPublicArg(std::string const& compiler, std::string const& unit) {
    auto& units = cPubArgs[compiler];
    if (std::find(units.begin(), units.end(), unit) != units.end()) return;
    units.emplace_back(unit);
    cArg[compiler] += unit;
  }

  void addInclude(std::string const& s, bool const is_public = 1) {
    incs.push_back({s, is_public});
  }
  void addLibpath(std::string const& s) { paths.push_back(s); }
  void addLib(std::string const& s) { libs.push_back(s); }

  void prependLinkString(std::string const& s) { lnk = s + " " + lnk; }

  CompilationInfo const& compilationInfo() const { return m_cInfo; }
  void compilationInfo(CompilationInfo const& info) { m_cInfo = info; }

  // ApplicationContext adapts all of the above (plus sourceMap/mode/envVars)
  // to the mkn::kul::lang::Context/CompilerState surface a Module or Compiler
  // backend consumes, so Application itself doesn't have to implement them.
  Context& context() { return ctx_; }
  Context const& context() const { return ctx_; }

  auto root() const { return ro; }

  std::string baseLibFilename() const {
    std::string const n = project().schema().name;
    return out.empty() ? inst ? p.empty() ? n : n + "_" + p : n : out;
  }
  auto binaryFile() const {
    auto const name(out.empty() ? project().schema().name : out);
    auto const install = mkn::kul::Dir(inst ? inst.real() : buildDir());
    return mkn::kul::File(install.join(name));
  }
  SourceMap sourceMap() const;

  static std::vector<Application*> CREATE(mkn::kul::cli::Args const& args)
      KTHROW(mkn::kul::Exception);
  static std::vector<Application*> CREATE(int16_t argc, char* argv[]) KTHROW(mkn::kul::Exception);

  // "-v": version, OS and optional features
  static std::string VERSION();
  // "-vv": compile time configuration of this binary
  static std::string BUILD_CONFIG();

  static mkn::kul::env::Var PARSE_ENV_ENTRY(schema::EnvEntry const&, Application const&);
  static mkn::kul::env::Var PARSE_PROFILE_NAME(YAML::Node const&, Application* = nullptr);

  static std::string hash(std::string in) {
    std::stringstream ss;
    ss << std::hex << std::hash<std::string>()(in);
    return ss.str();
  }

  std::string hash() { return hash(project().dir().real()) + "_" + hash(p.empty() ? "@" : p); }

 protected:
  CompilationInfo m_cInfo;
  ApplicationContext ctx_{*this};

  bool ig = 1, isMod = 0, ro = 0, su = 0, ready = 0;  // su: setup() ran, ready: and finished
  bool ms = 0;  // ms: mode stated, by a profile's mode: or -K/-S
  bool rp = 0;  // rp: its properties resolved (resolveProperties)
  Application const* par = nullptr;
  Application* sup = nullptr;
  Application* wp = nullptr;  // a walked project's parent
  bool fnd = 0;               // findables() done, once
  bool fin = 0;               // inheritFinds() done, once
  // what findables() found here or inherited, in order: what a walked child inherits
  std::vector<std::string> found_incs, found_paths;
  compiler::Mode m{compiler::Mode::SHAR};
  std::string arg, bin, lang, lnk, out, scr, scv;
  std::optional<Source> main_;
  std::string const wpp;  // asked for: a walked project's parent's profile (p, if its own)
  std::string p;          // OWN_PROFILE(wpp) again once -u / -U reloaded the file
  mkn::kul::Dir bd, inst;
  std::unordered_map<This const*, YAML::Node> modIArgs, modCArgs, modLArgs, modTArgs, modPArgs;
  maiken::Project const& proj;
  mkn::kul::hash::map::S2T<mkn::kul::hash::map::S2S> fs;
  mkn::kul::hash::map::S2S cArg, cLnk, ps;
  Parsed<TestParser> tests;
  std::vector<std::string> pubArgs;
  mkn::kul::hash::map::S2T<std::vector<std::string>> cPubArgs;
  mkn::kul::hash::map::S2T<mkn::kul::hash::set::String> args;
  std::vector<Application*> deps, modDeps, rdeps;
  std::vector<std::shared_ptr<ModuleLoader>> mods;
  std::vector<mkn::kul::env::Var> evs;
  std::vector<std::string> compile_args;
  Parsed<LibraryParser> libs;
  Parsed<LibraryPathParser> paths;
  Parsed<SourceParser> srcs;
  Parsed<SkipParser> skip;
  Parsed<IncludeParser> incs;
  mkn::kul::SCM const* scm = 0;
  std::vector<ProjectInfo> subs;
};

class Applications : public Constants {
 public:
  static Applications& INSTANCE() {
    static Applications a;
    return a;
  }
  Application* getOrCreate(maiken::Project const& proj, std::string const& _profile = "",
                           bool setup = 1) KTHROW(mkn::kul::Exception);

  Application* getOrCreateRoot(maiken::Project const& proj, std::string const& _profile = "",
                               bool setup = 1) KTHROW(mkn::kul::Exception);

  Application* getOrNullptr(std::string const& project);

  std::vector<Application const*> applicationsFor(Project const& project) const {
    std::vector<Application const*> ret;
    for (auto const& profile : m_apps.at(project.file())) ret.emplace_back(profile.second);
    return ret;
  }

  // every application, in the order made
  void for_each(auto&& fn) {
    for (auto const& app : m_appPs) fn(*app);
  }

  // Destroys all applications, unloading their modules. Called before main returns so module
  // destructors run while other singletons (e.g. LogMan) are still alive.
  void clear() {
    m_apps.clear();
    m_appPs.clear();
  }

 private:
  mkn::kul::hash::map::S2T<mkn::kul::hash::map::S2T<Application*>> m_apps;
  std::vector<std::unique_ptr<Application>> m_appPs;
  Applications() {}
};

// Shared by ThreadingCompiler (real builds) and ApplicationContext::per_compiler_command
// (command generation/introspection, e.g. clang-tidy) so both produce a
// CompilationUnit/CompileDAO via the exact same resolution logic.
std::vector<std::string> resolve_includes(Application const& app);
// without: compiler flag parts left out, e.g. "lto", see mkn::kul::lang::Flags
CompilationUnit build_compilation_unit(Application const& app, std::vector<std::string> const& incs,
                                       std::pair<maiken::Source, std::string> const& pair,
                                       std::vector<std::string> const& without = {})
    KTHROW(mkn::kul::Exception);

std::vector<Source> tests_for(Application const& app);
std::vector<std::pair<Source, std::string>> all_sources_from(Application const& app,
                                                             Application::SourceMap const& sources,
                                                             mkn::kul::hash::set::String& objects);

class ThreadingCompiler : public Constants {
 private:
  maiken::Application& app;
  std::vector<std::string> incs;

 public:
  ThreadingCompiler(maiken::Application& app) : app(app), incs(resolve_includes(app)) {}

  CompilationUnit compilationUnit(std::pair<maiken::Source, std::string> const& pair) const
      KTHROW(mkn::kul::Exception) {
    return build_compilation_unit(app, incs, pair);
  }
};

class ModuleMinimiser {
  friend class maiken::Application;

 private:
  static void add(std::vector<maiken::Application*> const& mods,
                  mkn::kul::hash::map::S2T<maiken::Application*>& apps) {
    for (auto* const m : mods)
      if (!apps.count(m->buildDir().real())) apps.insert(m->buildDir().real(), m);
  }

 public:
  static mkn::kul::hash::map::S2T<maiken::Application*> modules(maiken::Application& app) {
    mkn::kul::hash::map::S2T<maiken::Application*> apps;
    add(app.moduleDependencies(), apps);
    for (auto const* dep : app.dependencyWalk(Application::Walk::bottom_up))
      add(dep->moduleDependencies(), apps);
    return apps;
  }
};

class CommandStateMachine : public Constants {
  friend class maiken::Application;
  friend class maiken::Processor;

 public:
  static CommandStateMachine& INSTANCE() {
    static CommandStateMachine a;
    return a;
  }
  static bool has(std::string const& cmd) { return INSTANCE().cmds.count(cmd); }
  static bool has_acted() {
    return mkn::kul::any_of(build_commands, [](auto const& key) { return has(key); });
  }

  mkn::kul::hash::set::String const& commands() const { return cmds; }

  bool main() const { return _main; }

 private:
  CommandStateMachine() { reset(); }

  void main(bool m) { _main = m; }
  void add(std::string const& s) { cmds.insert(s); }

  void reset() {
    cmds.clear();
    for (auto const& s : maiken::AppVars::INSTANCE().commands()) cmds.insert(s);
  }

  bool _main = 1;
  mkn::kul::hash::set::String cmds;

  static inline std::array<std::string, 3> build_commands{STR_BUILD, STR_COMPILE, STR_LINK};
};

class BuildRecorder {
  friend class maiken::Application;

 private:
  mkn::kul::hash::set::String builds;
  static BuildRecorder& INSTANCE() {
    static BuildRecorder a;
    return a;
  }
  void add(std::string const& k) { builds.insert(k); }
  bool has(std::string const& k) { return builds.count(k); }
};

class CompilerValidation : public Constants {
 public:
  static void check_compiler_for(maiken::Application const& app,
                                 Application::SourceMap const& sources);
};
}  // namespace maiken

#include "maiken/processor.hpp"
#endif /* MAIKEN_APP_HPP */
