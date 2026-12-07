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
#include <unordered_set>
#include <utility>
#include <vector>

namespace maiken {
namespace {
// a sub: line without (url) is a directory of the project: its tests, not a checkout
bool sub_is_dir(std::string const& line) { return line.find('(') == std::string::npos; }

// a directory's profile: its [profile], "@" its top level, else the holder's (empty: top level)
std::string sub_dir_profile(std::string const& selected, std::string const& holder) {
  if (selected == "@") return "";
  return selected.size() ? selected : holder;
}

// the test: entries of profile (and of its parents, the first found; empty: the top level) in
//  dir/mkn.yaml, as paths from the project's directory, then those of its own sub: directories;
//  each directory once
void sub_dir_tests(Application const& app, std::string dir, std::string profile,
                   mkn::kul::hash::map::S2S& tests, std::unordered_set<std::string>& seen) {
  auto const& STR_NAME = Constants::STR_NAME;
  if (dir.size() > 1 && dir.substr(0, 2) == "./") dir = dir.substr(2);
  while (dir.size() > 1 && dir.back() == '/') dir.pop_back();
  mkn::kul::Dir const d{dir};
  mkn::kul::File const yaml{"mkn.yaml", d};
  if (!d || !yaml) KEXIT(1, "sub: no mkn.yaml in directory ", dir);
  if (!seen.insert(d.real()).second) KEXIT(1, "sub: directory reached twice ", dir);
  auto const root = YAML::LoadFile(yaml.real());
  auto const join = [&](std::string file) {
    if (file.size() > 1 && file.substr(0, 2) == "./") file = file.substr(2);
    return dir + "/" + file;
  };
  bool tested = false;
  std::unordered_set<std::string> chain;  // the profiles followed: a parent cycle never ends
  for (std::string p = profile;;) {
    YAML::Node node;
    if (!chain.insert(p.empty() ? "@" : p).second)
      KEXIT(1, "sub: profile cycle at ", p.empty() ? "@" : p, " in ", yaml.real());
    if (p.empty())
      node.reset(root);  // the top level
    else {
      bool found = false;
      for (auto const& n : root[Constants::STR_PROFILE])
        if (n[STR_NAME] && n[STR_NAME].Scalar() == p) node.reset(n), found = true;
      if (!found) KEXIT(1, "sub: no profile ", p, " in ", yaml.real());
    }
    if (!tested && node[Constants::STR_TEST]) {
      tested = true;
      for (auto const& pair : Project::populate_tests(node[Constants::STR_TEST]))
        tests.insert(join(Properties::RESOLVE(app, pair.first)), "");
    }
    if (node[Constants::STR_SUB])
      for (auto const& l : mkn::kul::String::LINES(node[Constants::STR_SUB].Scalar()))
        for (auto const& line : mkn::kul::cli::asArgs(Properties::RESOLVE(app, l)))
          if (sub_is_dir(line)) {
            auto const pInfo = ProjectInfo::PARSE_LINE(line, "sub");
            // the default: the profile of the same name as this one, the top level's from it
            sub_dir_tests(app, join(pInfo.name), sub_dir_profile(pInfo.profiles, p), tests, seen);
          }
    if (!node[Constants::STR_PARENT]) break;  // the top level's parent too, as setup follows
    p = Properties::RESOLVE(app, node[Constants::STR_PARENT].Scalar());
  }
}
}  // namespace

void sub_initializer(Application const& app, std::vector<YAML::Node> const& nodes) {
  auto const& STR_NAME = Constants::STR_NAME;
  auto const& STR_PARENT = Constants::STR_PARENT;
  auto const& STR_SUB = Constants::STR_SUB;

  auto const process = [&](auto n) {
    if (n[STR_SUB] && n[STR_SUB].IsScalar()) {
      auto const lines = mkn::kul::String::LINES(n[STR_SUB].Scalar());
      for (auto const& input_line : lines) {
        for (auto const& line : mkn::kul::cli::asArgs(Properties::RESOLVE(app, input_line))) {
          if (sub_is_dir(line)) continue;  // a directory of tests: Application::setup
          auto const pInfo = ProjectInfo::PARSE_LINE(line, "sub");
          mkn::kul::Dir const local{pInfo.local};
          if (!local)
            SCMGetter::GET(local, pInfo.scm)
                ->co(local.path(), SCMGetter::REPO(local, pInfo.scm), pInfo.version);
        }
      }
    }
  };

  std::string profile(app.profile());
  profile = app.profile().size() ? app.profile() : app.project().root()[STR_NAME].Scalar();

  bool c = true;
  while (c) {
    c = 0;
    for (auto const& n : nodes) {
      if (n[STR_NAME].Scalar() == profile) {
        process(n);
        profile = n[STR_PARENT] ? Properties::RESOLVE(app, n[STR_PARENT].Scalar()) : "";
        c = !profile.empty();
        break;
      }
    }
  }
}

}  // namespace maiken

void maiken::Application::setup() KTHROW(mkn::kul::Exception) {
  MKN_KUL_DBG_FUNC_ENTER;
  KLOG(TRC) << proj.dir();
  if (su) return;
  su = 1;

  if (scr.empty() && project().root()[STR_SCM])
    scr = Properties::RESOLVE(*this, project().root()[STR_SCM].Scalar());
  if (AppVars::INSTANCE().update() || AppVars::INSTANCE().fupdate()) {
    scmUpdate(AppVars::INSTANCE().fupdate());
    Projects::INSTANCE().reload(proj);
  }
  setSuper();
  if (scr.empty()) scr = project().root()[STR_NAME].Scalar();

  this->resolveProperties();
  this->preSetupValidation();
  std::string buildD = mkn::kul::Dir::JOIN(STR_BIN, p);
  if (p.empty()) buildD = mkn::kul::Dir::JOIN(STR_BIN, STR_BUILD);
  if (ro && AppVars::INSTANCE().nameOverride().size())  // -N
    buildD = mkn::kul::Dir::JOIN(STR_BIN, AppVars::INSTANCE().nameOverride());
  this->bd = mkn::kul::Dir(project().dir().join(buildD));
  std::string profile(p);

  std::vector<YAML::Node> nodes;
  if (profile.empty()) {
    nodes.push_back(project().root());
    profile = project().root()[STR_NAME].Scalar();
  }
  if (project().root()[STR_PROFILE])
    for (std::size_t i = 0; i < project().root()[STR_PROFILE].size(); i++)
      nodes.push_back(project().root()[STR_PROFILE][i]);

  sub_initializer(*this, nodes);

  auto getIfMissing = [&](YAML::Node const& n, bool const mod) {
    mkn::kul::os::PushDir pushd(mkn::kul::env::CWD());
    mkn::kul::Dir projectDir(resolveDepOrModDirectory(n, mod));
    if (!projectDir.is()) loadDepOrMod(n, projectDir, mod);
  };

  bool c = 1;
#if MKN_WITH_MKN_MOD
  std::vector<YAML::Node> mod_nodes;
  if (this->ro) modArgs(AppVars::INSTANCE().mods(), mod_nodes, getIfMissing);

  while (c) {
    c = 0;
    for (auto const& n : nodes) {
      if (n[STR_NAME].Scalar() != profile) continue;
      if (n[STR_MOD]) {
        if (n[STR_MOD].IsScalar()) {
          for (auto const& mod_str : mkn::kul::String::LINES(n[STR_MOD].Scalar()))
            modArgs(mod_str, mod_nodes, getIfMissing);
        } else if (n[STR_MOD].IsSequence()) {
          bool moreso = 1, stringo = 0;
          for (auto const& mod : n[STR_MOD]) {
            if (stringo && !mod.IsScalar()) KEXIT(1, "NO");
            if (mod.IsScalar()) {
              stringo = 1, moreso = 0;
              for (auto const& mod_str : mkn::kul::String::LINES(mod.Scalar()))
                modArgs(mod_str, mod_nodes, getIfMissing);
            }
          }
          if (moreso) {
            for (auto const& mod : n[STR_MOD]) getIfMissing(mod, 1);
            popDepOrMod(n, modDeps, STR_MOD, 1);
          }
        } else {
          KEXIT(1, "NO");
        }
      }
      if (n[STR_IF_MOD] && n[STR_IF_MOD][MKN_KUL_STR(MKN_KUL_OS)]) {
        for (auto const& mod : n[STR_IF_MOD][MKN_KUL_STR(MKN_KUL_OS)]) getIfMissing(mod, 1);
        popDepOrMod(n[STR_IF_MOD], modDeps, MKN_KUL_STR(MKN_KUL_OS), 1);
      }
      profile = n[STR_PARENT] ? Properties::RESOLVE(*this, n[STR_PARENT].Scalar()) : "";
      c = !profile.empty();
      break;
    }
  }

  {
    YAML::Node mod_node;
    mod_node[STR_MOD] = mod_nodes;
    popDepOrMod(mod_node, modDeps, STR_MOD, 1);
  }

  {
    auto depLevel(AppVars::INSTANCE().dependencyLevel());
    for (auto* mod : modDeps) {
      mod->buildDepVec(AppVars::INSTANCE().dependencyString());
      mod->ig = 0;  // "+" ignores the root project, never a module (it must be built to load)
    }
    AppVars::INSTANCE().dependencyLevel(depLevel);
  }
#endif

  std::vector<YAML::Node> with_nodes;
  if (this->ro) withArgs(AppVars::INSTANCE().with(), with_nodes, getIfMissing, 0);
  YAML::Node with_node;

  c = 1;
  profile = p.size() ? p : project().root()[STR_NAME].Scalar();
  while (c) {
    c = 0;
    for (auto const& n : nodes) {
      if (n[STR_NAME].Scalar() != profile) continue;
      if (n[STR_WITH])
        for (auto const& with_str : mkn::kul::cli::asArgs(n[STR_WITH].Scalar()))
          withArgs(with_str, with_nodes, getIfMissing, 0);
      if (n[STR_DEP]) {
        if (n[STR_DEP].IsScalar())
          for (auto const& with_str : mkn::kul::cli::asArgs(n[STR_DEP].Scalar()))
            withArgs(with_str, with_nodes, getIfMissing, 1);
        else if (n[STR_DEP].IsSequence())
          for (auto const& dep : n[STR_DEP]) getIfMissing(dep, 0);
        else
          KEXCEPTION(STR_DEP, " is invalid type");
      }

      popDepOrMod(n, deps, STR_DEP, 0);
      populateMaps(n);

      if (n[STR_IF_DEP] && n[STR_IF_DEP][MKN_KUL_STR(MKN_KUL_OS)]) {
        auto node = n[STR_IF_DEP][MKN_KUL_STR(MKN_KUL_OS)];
        if (node.IsScalar()) {
          for (auto const& with_str : mkn::kul::cli::asArgs(node.Scalar()))
            withArgs(with_str, with_nodes, getIfMissing, 1);
        } else if (node[STR_DEP].IsSequence()) {
          for (auto const& dep : node) getIfMissing(dep, 0);
          popDepOrMod(n[STR_IF_DEP], deps, MKN_KUL_STR(MKN_KUL_OS), 0);
        } else
          KEXCEPTION(STR_DEP, " is invalid type");
      }
      profile = n[STR_PARENT] ? Properties::RESOLVE(*this, n[STR_PARENT].Scalar()) : "";
      c = !profile.empty();
      break;
    }
  }

  with_node[STR_DEP] = with_nodes;
  popDepOrMod(with_node, deps, STR_DEP, 0, 1);

  for (auto const* ptr : Settings::INSTANCE().chain())
    if (auto const node = ptr->root()[STR_INC])
      for (auto const& l : mkn::kul::String::LINES(node.Scalar()))
        for (auto const& s : mkn::kul::cli::asArgs(l))
          if (s.size()) {
            mkn::kul::Dir d(Properties::RESOLVE(*ptr, s));  // the settings file's own, -X
            if (d)
              incs.push_back(std::make_pair(d.real(), false));
            else
              KEXIT(1, "include does not exist\n", d.path(), "\n", ptr->file());
          }
  for (auto const* ptr : Settings::INSTANCE().chain())
    if (auto const node = ptr->root()[STR_PATH])
      for (auto const& l : mkn::kul::String::LINES(node.Scalar()))
        for (auto const& s : mkn::kul::cli::asArgs(l))
          if (s.size()) {
            mkn::kul::Dir d(Properties::RESOLVE(*ptr, s));  // the settings file's own, -X
            if (d)
              paths.push_back(d.real());
            else
              KEXIT(1, "library path does not exist\n", d.path(), "\n", ptr->file());
          }

  this->populateMapsFromDependencies();
  std::vector<std::string> fileStrings{STR_ARCHIVER, STR_COMPILER, STR_LINKER};

  for (auto const* ptr : Settings::INSTANCE().chain())
    if (ptr->root()[STR_FILE])
      for (auto const& c : ptr->root()[STR_FILE])
        for (auto const& s : fileStrings)
          for (auto const& t : mkn::kul::String::SPLIT(c[STR_TYPE].Scalar(), ':'))
            if (fs[t].count(s) == 0 && c[s])
              fs[t].insert(s, Properties::RESOLVE(*ptr, c[s].Scalar()));

  if (fs.empty()) {
    for (auto const* ptr : Settings::INSTANCE().chain())
      KOUT(NON) << "No file tag in Settings file: " << ptr->file();
    KEXIT(1, "No file types found, review settings.yaml files shown above");
  }

  this->postSetupValidation();
  profile = p.size() ? p : project().root()[STR_NAME].Scalar();
  bool nm = 1;
  c = 1;
  mkn::kul::hash::map::S2S sub_tests;  // sub: directories' tests, after the profile's own
  std::unordered_set<std::string> sub_seen;

  while (c) {
    c = 0;
    for (auto const& n : nodes) {
      if (n[STR_NAME].Scalar() != profile) continue;
      if (n[STR_MODE] && nm) {
        this->mode(compiler::mode_from(n[STR_MODE].Scalar()));
        nm = 0;
      }
      if (out.empty() && n[STR_OUT]) out = Properties::RESOLVE(*this, n[STR_OUT].Scalar());
      if (!main_ && n[STR_MAIN]) addMainLine(n[STR_MAIN].Scalar());
      if (tests.empty() && n[STR_TEST]) tests = Project::populate_tests(n[STR_TEST]);
      if (ro && n[STR_SUB])  // directories of tests, built with this profile
        for (auto const& l : mkn::kul::String::LINES(n[STR_SUB].Scalar()))
          for (auto const& line : mkn::kul::cli::asArgs(Properties::RESOLVE(*this, l)))
            if (sub_is_dir(line)) {
              // the default: the profile of the same name as the one holding the line, the top
              //  level's from the top level
              auto const pInfo = ProjectInfo::PARSE_LINE(line, "sub");
              auto const holder = n.is(project().root()) ? "" : n[STR_NAME].Scalar();
              sub_dir_tests(*this, pInfo.name, sub_dir_profile(pInfo.profiles, holder), sub_tests,
                            sub_seen);
            }
      if (lang.empty() && n[STR_LANG]) lang = n[STR_LANG].Scalar();
      profile = n[STR_PARENT] ? Properties::RESOLVE(*this, n[STR_PARENT].Scalar()) : "";
      c = !profile.empty();
      break;
    }
  }

  for (auto const& pair : sub_tests) tests.insert(pair.first, pair.first);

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

  profile = p.size() ? p : project().root()[STR_NAME].Scalar();
  if (ro && AppVars::INSTANCE().installOverride().size()) {  // -i, supercedes the install tag
    inst = mkn::kul::Dir(AppVars::INSTANCE().installOverride());
    if (!inst && !inst.mk()) KEXIT(1, "-i/--install is not a valid directory: " + inst.path());
    inst = mkn::kul::Dir(inst.real());
  }
  c = 1;
  while (c) {
    c = 0;
    for (auto const& n : nodes) {
      if (n[STR_NAME].Scalar() != profile) continue;
      if (inst.path().empty() && n[STR_INSTALL]) {
        inst = mkn::kul::Dir(Properties::RESOLVE(*this, n[STR_INSTALL].Scalar()));
        if (!inst && !inst.mk())
          KEXIT(1, "install tag is not a valid directory\n" + project().dir().path());
        inst = mkn::kul::Dir(inst.real());
      }

      // pub: each matching value is a public argument unit, see addPublicArg
      auto ifArgOrLnk = [&](auto const& n, auto const& nName, std::string& var,
                            mkn::kul::hash::map::S2S& cVal, bool const pub = false) {
        if (n[nName])
          for (YAML::const_iterator it = n[nName].begin(); it != n[nName].end(); ++it) {
            std::string left(it->first.Scalar());
            if (left.find("_") != std::string::npos) {
              if (left.substr(0, left.find("_")) == MKN_KUL_STR(MKN_KUL_OS))
                left = left.substr(left.find("_") + 1);
              else
                continue;
            }

            std::stringstream ifArg_ss;
            for (auto const& s : mkn::kul::cli::asArgs(it->second.Scalar()))
              ifArg_ss << Properties::RESOLVE(*this, s) << " ";
            auto ifArg = ifArg_ss.str();

            bool isCVal = 0;
            for (auto const& s : maiken::Compilers::INSTANCE().keys()) {
              isCVal = (left == s);
              if (isCVal) break;
            }
            if (isCVal) {
              if (pub)
                addPublicArg(left, ifArg);
              else
                cVal[left] = cVal[left] + ifArg;
              continue;
            }
            auto trues = {lang.empty() && left == STR_BIN, !main_ && left == STR_LIB,
                          m == compiler::Mode::SHAR && left == STR_SHARED,
                          m == compiler::Mode::STAT && left == STR_STATIC,
                          left == MKN_KUL_STR(MKN_KUL_OS)};

            if (!std::any_of(trues.begin(), trues.end(), [](bool b) { return b; })) continue;
            if (pub)
              addPublicArg(ifArg);
            else
              var += ifArg;
          }
      };

      ifArgOrLnk(n, STR_IF_ARG, arg, cArg);
      if (n[STR_PUB_ARG] && n[STR_PUB_ARG].IsMap())  // keyed as if_arg
        ifArgOrLnk(n, STR_PUB_ARG, arg, cArg, true);
      ifArgOrLnk(n, STR_IF_LNK, lnk, cLnk);

      auto if_inc_src = [&](auto const& node, auto str, auto fn) {
        try {
          if (node[str])
            for (auto it = node[str].begin(); it != node[str].end(); ++it)
              if (it->first.Scalar() == MKN_KUL_STR(MKN_KUL_OS))
                for (auto const& s : mkn::kul::String::LINES(it->second.Scalar())) (this->*fn)(s);
        } catch (mkn::kul::StringException const&) {
          KEXIT(1, std::string(str) + " contains invalid bool value\n" + project().dir().path());
        }
      };

      if_inc_src(n, STR_IF_INC, &maiken::Application::addIncludeLine);
      if_inc_src(n, STR_IF_SRC, &maiken::Application::addSourceLine);

      if (n[STR_IF_LIB])
        for (YAML::const_iterator it = n[STR_IF_LIB].begin(); it != n[STR_IF_LIB].end(); ++it)
          if (it->first.Scalar() == MKN_KUL_STR(MKN_KUL_OS))
            for (auto const& s : mkn::kul::String::SPLIT(it->second.Scalar(), ' '))
              if (s.size()) libs.push_back(Properties::RESOLVE(*this, s));

      profile = n[STR_PARENT] ? Properties::RESOLVE(*this, n[STR_PARENT].Scalar()) : "";
      c = !profile.empty();
      break;
    }
  }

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
