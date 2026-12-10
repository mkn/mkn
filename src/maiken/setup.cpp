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
#include "mkn/kul/dbg.hpp"
#include "maiken/compiler/compilers.hpp"
#include "maiken/app.hpp"
#include "maiken/deps.hpp"
#include "maiken/query.hpp"
#include "maiken/scm.hpp"
#include "maiken/regex.hpp"
#include "maiken/property.hpp"
#include "maiken/compiler.hpp"
#include "maiken/defs.hpp"
#include "maiken/global.hpp"
#include "maiken/project.hpp"
#include "maiken/settings.hpp"
#include "mkn/kul/cli.hpp"
#include "mkn/kul/defs.hpp"
#include "mkn/kul/env.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/lang/cpp/compilers.hpp"
#include "mkn/kul/log.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/string.hpp"

#if MKN_WITH_MKN_MOD
#include "mkn/mod/def.hpp"
#endif  // MKN_WITH_MKN_MOD

#include <algorithm>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace maiken {
void sub_initializer(Application const& app) {
  for (auto const* keys : app.profileKeys())
    if (keys->sub)
      for (auto const& input_line : mkn::kul::String::LINES(*keys->sub))
        for (auto const& line : mkn::kul::cli::asArgs(Properties::RESOLVE(app, input_line))) {
          auto const pInfo = ProjectInfo::PARSE_LINE(line, "sub");
          mkn::kul::Dir const local{pInfo.local};
          if (!local)
            SCMGetter::GET(local, pInfo.scm)
                ->co(local.path(), SCMGetter::REPO(local, pInfo.scm), pInfo.version);
        }
}

}  // namespace maiken

void maiken::Application::setup() KTHROW(mkn::kul::Exception) {
  MKN_KUL_DBG_FUNC_ENTER;
  KLOG(TRC) << proj.dir();
  if (su) return;
  su = 1;

  setupScm();
  this->resolveProperties();
  this->preSetupValidation();
  setFanParent();  // parent: as resolved and validated in this file
  setupBuildDir();
  sub_initializer(*this);
#if MKN_WITH_MKN_MOD
  resolveModules();
#endif
  resolveDependencies();
  addSettingsPaths();
  this->populateMapsFromDependencies();
  resolveFileTypes();
  this->postSetupValidation();
  resolveTargets();
  resolveInstall();
  applyConditionals();
  inheritFanParent();
  resolveTests();
  ready = 1;
}

// scm: (else the project's name) and super:, after -u / -U updated the project
void maiken::Application::setupScm() KTHROW(mkn::kul::Exception) {
  if (scr.empty() && project().schema().scm)
    scr = Properties::RESOLVE(*this, *project().schema().scm);
  if (AppVars::INSTANCE().update() || AppVars::INSTANCE().fupdate()) {
    scmUpdate(AppVars::INSTANCE().fupdate());
    Projects::INSTANCE().reload(proj);
  }
  setSuper();
  if (scr.empty()) scr = project().schema().name;
}

// bin/<profile>, bin/build without one, bin/<-N>
void maiken::Application::setupBuildDir() {
  std::string buildD = mkn::kul::Dir::JOIN(STR_BIN, p);
  if (p.empty()) buildD = mkn::kul::Dir::JOIN(STR_BIN, STR_BUILD);
  if (ro && AppVars::INSTANCE().nameOverride().size())  // -N
    buildD = mkn::kul::Dir::JOIN(STR_BIN, AppVars::INSTANCE().nameOverride());
  this->bd = mkn::kul::Dir(project().dir().join(buildD));
}

#if MKN_WITH_MKN_MOD
// -m, then each profile's mod: and if_mod:, each module's own dependencies resolved
void maiken::Application::resolveModules() KTHROW(mkn::kul::Exception) {
  std::string const os = MKN_KUL_STR(MKN_KUL_OS);
  std::vector<schema::Mod> mod_specs;  // given as lines: -m, mod: lines
  auto const lines = [&](std::string const& line) {
    for (auto& spec : deps::mod_specs(*this, line)) {
      deps::fetch_if_missing(*this, spec, 1);
      mod_specs.push_back(std::move(spec));
    }
  };
  if (this->ro) lines(AppVars::INSTANCE().mods());
  auto const mods = [&](schema::list_of<schema::Mod> const& list) {
    if (list.index() == 0) {
      for (auto const& spec : std::get<0>(list)) deps::fetch_if_missing(*this, spec, 1);
      popDepOrMod(std::get<0>(list), modDeps, 1);
    } else
      for (auto const& s : std::get<1>(list))
        for (auto const& line : mkn::kul::String::LINES(s)) lines(line);
  };
  for (auto const* keys : profileKeys()) {
    if (keys->mod) mods(*keys->mod);
    for (auto const& [key, list] : keys->if_mod)
      if (key == os) mods(list);
  }
  popDepOrMod(mod_specs, modDeps, 1);

  {
    auto depLevel(AppVars::INSTANCE().dependencyLevel());
    for (auto* mod : modDeps) {
      mod->buildDepVec(AppVars::INSTANCE().dependencyString());
      mod->ig = 0;  // "+" ignores the root project, never a module (it must be built to load)
    }
    AppVars::INSTANCE().dependencyLevel(depLevel);
  }
}
#endif

// -w, then each profile's with:, dep: (and self:), its own keys (populateMaps) and if_dep:
void maiken::Application::resolveDependencies() KTHROW(mkn::kul::Exception) {
  std::string const os = MKN_KUL_STR(MKN_KUL_OS);
  std::vector<schema::Mod> with_specs;  // given as lines: -w, with:, dep: lines
  auto const lines = [&](std::string const& line, bool const dep) {
    for (auto& with : deps::with_specs(*this, line, dep)) {
      if (with.define) arg += *with.define;
      deps::fetch_if_missing(*this, with.spec, 0);
      with_specs.push_back(std::move(with.spec));
    }
  };
  if (this->ro) lines(AppVars::INSTANCE().with(), 0);
  // a dep: list's maps, each fetched if missing; its lines to with_specs
  auto const dep_maps = [&](schema::list_of<schema::Dep> const& list) {
    std::vector<schema::Mod> maps;
    if (list.index() == 0)
      for (auto const& spec : std::get<0>(list)) {
        deps::fetch_if_missing(*this, spec, 0);
        maps.push_back(schema::Mod{spec});
      }
    else
      for (auto const& s : std::get<1>(list))
        for (auto const& with_str : mkn::kul::cli::asArgs(s)) lines(with_str, 1);
    return maps;
  };
  std::vector<YAML::Node> nodes;  // profileKeys' nodes: the same walk
  for (auto const& n : profileNodes()) nodes.push_back(n);
  std::size_t i = 0;
  for (auto const* keys : profileKeys()) {
    if (keys->with)
      for (auto const& with_str : mkn::kul::cli::asArgs(*keys->with)) lines(with_str, 0);
    popDepOrMod(keys->dep ? dep_maps(*keys->dep) : std::vector<schema::Mod>{}, deps, 0, 0,
                keys->self);
    populateMaps(*keys, nodes.at(i++));
    for (auto const& [key, list] : keys->if_dep)
      if (key == os) popDepOrMod(dep_maps(list), deps, 0);
  }
  popDepOrMod(with_specs, deps, 0, 1);
}

// the settings files' inc: and path: (resolved in each file: its own properties, -X), as
//  split_paths: quotes group, backslashes are the path's
void maiken::Application::addSettingsPaths() KTHROW(mkn::kul::Exception) {
  namespace yaml = mkn::kul::yaml;
  for (auto const& o :
       settings_roots() | yaml::Extract{STR_INC} | yaml::Lines{} | Paths{} | Resolve{}) {
    mkn::kul::Dir const d(o.value);
    if (!d) KEXIT(1, "include does not exist\n", d.path(), "\n", o.origin->file());
    incs.emplace_back(d.real(), false);
  }
  for (auto const& o :
       settings_roots() | yaml::Extract{STR_PATH} | yaml::Lines{} | Paths{} | Resolve{}) {
    mkn::kul::Dir const d(o.value);
    if (!d) KEXIT(1, "library path does not exist\n", d.path(), "\n", o.origin->file());
    paths.push_back(d.real());
  }
}

// each file type's tools, the first file of the chain giving one first
void maiken::Application::resolveFileTypes() KTHROW(mkn::kul::Exception) {
  for (auto const* settings : Settings::INSTANCE().chain())
    for (auto const& file : settings->schema().file) {
      auto const add = [&](std::string const& key, std::string const& tool) {
        for (auto const& t : mkn::kul::String::SPLIT(file.type, ':'))
          if (fs[t].count(key) == 0) fs[t].insert(key, Properties::RESOLVE(*settings, tool));
      };
      if (file.archiver) add(STR_ARCHIVER, *file.archiver);
      add(STR_COMPILER, file.compiler);
      if (file.linker) add(STR_LINKER, *file.linker);
    }

  if (fs.empty()) {
    for (auto const* ptr : Settings::INSTANCE().chain())
      KOUT(NON) << "No file tag in Settings file: " << ptr->file();
    KEXIT(1, "No file types found, review settings.yaml files shown above");
  }
}

// mode, out, main, test and lang: each the profile's own, else the nearest parent's
void maiken::Application::resolveTargets() KTHROW(mkn::kul::Exception) {
  bool nm = 1;
  for (auto const* keys : profileKeys()) {
    if (keys->mode && nm) {
      this->mode(compiler::mode_from(*keys->mode));
      nm = 0;
    }
    if (out.empty() && keys->out) out = Properties::RESOLVE(*this, *keys->out);
    if (!main_ && keys->main) addMainLine(*keys->main);
    if (tests.empty() && keys->test) tests = Project::populate_tests(*keys->test);
    if (lang.empty() && keys->lang) lang = *keys->lang;
  }

  if (nm && fan && fan->ms) {  // a mode the parent in another file states, as its own
    this->mode(fan->m);
    nm = 0;
  }
  if (!main_ && lang.empty()) resolveLang();
  if (par) {
    if (main_ && lang.empty()) lang = main_->in.substr(main_->in.rfind(".") + 1);
    main_ = {};
  }

  if (nm) {
    if (AppVars::INSTANCE().shar())
      m = compiler::Mode::SHAR;
    else if (AppVars::INSTANCE().stat())
      m = compiler::Mode::STAT;
  }
  ms = !nm || AppVars::INSTANCE().shar() || AppVars::INSTANCE().stat();
  // a dependency that may be prebuilt is static unless a mode is stated, before if_arg / pub_arg
  //  keyed static: or shared: are read so its headers match the binary, e.g. no dllimport
  if (!ro && (!ms || m == compiler::Mode::NONE) && wantsPrebuilt()) m = compiler::Mode::STAT;
}

// -i, else the first install: of the profile and its parents
void maiken::Application::resolveInstall() KTHROW(mkn::kul::Exception) {
  if (ro && AppVars::INSTANCE().installOverride().size()) {  // -i, supercedes the install tag
    inst = mkn::kul::Dir(AppVars::INSTANCE().installOverride());
    if (!inst && !inst.mk()) KEXIT(1, "-i/--install is not a valid directory: " + inst.path());
    inst = mkn::kul::Dir(inst.real());
  }
  if (inst.path().empty())
    for (auto const* keys : profileKeys())
      if (keys->install) {
        inst = mkn::kul::Dir(Properties::RESOLVE(*this, *keys->install));
        if (!inst && !inst.mk())
          KEXIT(1, "install tag is not a valid directory\n" + project().dir().path());
        inst = mkn::kul::Dir(inst.real());
        break;
      }
}

// if_arg, if_link, a map pub_arg, if_inc, if_src and if_lib: the entries for this build
void maiken::Application::applyConditionals() KTHROW(mkn::kul::Exception) {
  namespace yaml = mkn::kul::yaml;
  std::string const os = MKN_KUL_STR(MKN_KUL_OS);
  // keys of if_arg, if_link and a map pub_arg: [<os>_]<bin, lib, shared, static, an os or a
  //  compiler>, another os's skipped; of if_inc, if_src and if_lib: an os
  auto const is_os = [&](std::string const& key) { return key == os; };
  auto const for_os = [&](std::string const& key) {
    auto const at = key.find('_');
    return at == std::string::npos || key.substr(0, at) == os;
  };
  auto const at =
      [this](YAML::Node const n) -> mkn::kul::Generator<yaml::Found<Application const*>> {
    co_yield yaml::Found<Application const*>{n, this};
  };
  // pub: each matching value is a public argument unit, see addPublicArg
  auto const if_args = [&](YAML::Node const& n, std::string const& key, std::string& var,
                           mkn::kul::hash::map::S2S& cVal, bool const pub = false) {
    auto const& compilers = maiken::Compilers::INSTANCE().keys();
    for (auto const& e : at(n) | yaml::Extract{key} | yaml::Entries{} | yaml::When{for_os}) {
      auto const& k = e.value.key;
      auto const left = k.find('_') == std::string::npos ? k : k.substr(k.find('_') + 1);
      std::string ifArg;
      for (auto const& s : mkn::kul::cli::asArgs(e.value.value.Scalar()))
        ifArg += Properties::RESOLVE(*this, s) + " ";
      if (std::find(compilers.begin(), compilers.end(), left) != compilers.end()) {
        if (pub)
          addPublicArg(left, ifArg);
        else
          cVal[left] = cVal[left] + ifArg;
        continue;
      }
      bool const applies = (lang.empty() && left == STR_BIN) || (!main_ && left == STR_LIB) ||
                           (m == compiler::Mode::SHAR && left == STR_SHARED) ||
                           (m == compiler::Mode::STAT && left == STR_STATIC) || left == os;
      if (!applies) continue;
      if (pub)
        addPublicArg(ifArg);
      else
        var += ifArg;
    }
  };
  auto const if_lines = [&](YAML::Node const& n, std::string const& key, auto const add) {
    try {
      for (auto const& o : at(n) | yaml::Extract{key} | yaml::Entries{} | yaml::When{is_os} |
                               yaml::Values{} | yaml::Lines{})
        (this->*add)(o.value);
    } catch (mkn::kul::StringException const&) {
      KEXIT(1, key + " contains invalid bool value\n" + project().dir().path());
    }
  };

  for (auto const& n : profileNodes()) {
    if_args(n, STR_IF_ARG, arg, cArg);
    if_args(n, STR_PUB_ARG, arg, cArg, true);  // keyed as if_arg; a scalar pub_arg has no entries
    if_args(n, STR_IF_LNK, lnk, cLnk);
    if_lines(n, STR_IF_INC, &maiken::Application::addIncludeLine);
    if_lines(n, STR_IF_SRC, &maiken::Application::addSourceLine);
    // as split_paths: quotes group, backslashes are the path's
    for (auto const& o : at(n) | yaml::Extract{STR_IF_LIB} | yaml::Entries{} | yaml::When{is_os} |
                             yaml::Values{} | yaml::Lines{} | Paths{} | Resolve{})
      libs.push_back(o.value);
  }
}

// test: files: those of a known type built to bin/<profile>/test, the rest as given
void maiken::Application::resolveTests() {
  {
    mkn::kul::hash::map::S2S n_tests;
    mkn::kul::Dir testsD(buildDir().join("test"));
    for (auto const& pair : tests) {
      auto files = Regexer::RESOLVE(pair.first);
      if (files.empty()) files.emplace_back(pair.first);
      for (auto const& file : files) {
        auto const fileType = file.substr(file.rfind(".") + 1);
        if (fs.count(fileType) > 0) {
          testsD.mk();
          std::string name = mkn::kul::File(file).name();
          n_tests.insert(file, name.substr(0, name.rfind(".")));
        } else
          n_tests.insert(file, file);
      }
    }
    this->tests = n_tests;
  }
}
