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
#include "mkn/kul/io.hpp"
#include "maiken/app.hpp"
#include "maiken/scm.hpp"
#include "maiken/property.hpp"
#include "maiken/defs.hpp"
#include "maiken/git/git.hpp"
#include "maiken/global.hpp"
#include "maiken/project.hpp"
#include "mkn/kul/defs.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/log.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/proc.hpp"
#include "mkn/kul/scm.hpp"
#include "mkn/kul/string.hpp"
#include "yaml-cpp/yaml.h"

#include <optional>
#include <algorithm>
#include <exception>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

void maiken::Application::loadDepOrMod(schema::Dep const& spec, mkn::kul::Dir const& depOrMod,
                                       bool module) KTHROW(mkn::kul::Exception) {
  MKN_KUL_DBG_FUNC_ENTER;

  std::string const type = module ? "mod" : "dep";

  KOUT(NON) << MKN_PROJECT_NOT_FOUND << depOrMod;
#ifdef MKN_DISABLE_SCM
  KEXIT(1, "dep does not exist and remote retrieval is disabled - path: " + depOrMod.path());
#endif
  if (!spec.scm && !spec.name)
    KEXIT(1,
          "dep has no name or scm tag so cannot be resolved automatically from "
          "remote repositories - path: " +
              depOrMod.path());
  mkn::kul::os::PushDir project_pushd(this->project().dir());
  std::string const tscr(spec.scm ? Properties::RESOLVE(*this, *spec.scm) : *spec.name);
  std::string const v(spec.version ? Properties::RESOLVE(*this, *spec.version) : "");
  try {
    KOUT(NON) << SCMGetter::GET(depOrMod, tscr, module)
                     ->co(depOrMod.path(), SCMGetter::REPO(depOrMod, tscr, module), v);
  } catch (mkn::kul::scm::Exception const& e) {
    if (spec.name)
      if (mkn::kul::File const version{".mkn/" + type + "/ver/" + *spec.name}) version.rm();

    std::rethrow_exception(std::current_exception());
  }
  {
    mkn::kul::os::PushDir dep_pushd(depOrMod);

    if (MKN_REMOTE_EXEC) {
#ifdef _WIN32
      if (mkn::kul::File("mkn.bat").is() &&
          mkn::kul::proc::Call("mkn.bat", AppVars::INSTANCE().envVars()).run())
        KEXIT(1, "ERROR in " + depOrMod.path() + "/mkn.bat");
#else
      if (mkn::kul::File("mkn." + std::string(MKN_KUL_STR(MKN_KUL_OS)) + ".sh").is() &&
          mkn::kul::proc::Call("./mkn." + std::string(MKN_KUL_STR(MKN_KUL_OS)) + ".sh",
                               AppVars::INSTANCE().envVars())
              .run())
        KEXIT(1, "ERROR in " + depOrMod.path() + "/mkn." + std::string(MKN_KUL_STR(MKN_KUL_OS)) +
                     ".sh");
      else if (mkn::kul::File("mkn.sh").is() &&
               mkn::kul::proc::Call("./mkn.sh", AppVars::INSTANCE().envVars()).run())
        KEXIT(1, "ERROR in " + depOrMod.path() + "/mkn.sh");
#endif
    }
  }
}

std::optional<std::string> get_cache_version(std::string const& name, std::string const& type) {
  auto const cacheDirName = std::string{".mkn/"} + type + "/ver";
  if (mkn::kul::File const verFile{name, cacheDirName})
    return mkn::kul::io::Reader(verFile.full()).readLine();
  return std::nullopt;
}

void write_cache_version(std::string const& name, std::string const& version,
                         std::string const& type) {
  auto const cacheDirName = std::string{".mkn/"} + type + "/ver";
  mkn::kul::File const verFile{name, cacheDirName};
  if (verFile) return;
  verFile.dir().mk();
  mkn::kul::io::Writer(verFile.full()) << version;
}

mkn::kul::Dir maiken::Application::resolveDepOrModDirectory(schema::Dep const& spec, bool module) {
  MKN_KUL_DBG_FUNC_ENTER;

  std::string const type = module ? "mod" : "dep";

  std::string d;
  if (spec.local)
    d = Properties::RESOLVE(*this, *spec.local);
  else {
    std::string const depName(Properties::RESOLVE(*this, spec.name.value_or("")));
    d = AppVars::INSTANCE().properkeys().at(module ? "MKN_MOD_REPO" : "MKN_REPO");
    try {
      auto resolveSCMBranch = [&]() -> std::string {
        if (spec.version) return Properties::RESOLVE(*this, *spec.version);
        if (auto app = Applications::INSTANCE().getOrNullptr(depName))
          return app->project().dir().name();

        if (auto const version = get_cache_version(depName, type)) return *version;

        return Git::resolveSCMBranch(depName, type);
      };

      std::string version(resolveSCMBranch());
      if (MKN_REP_VERS_DOT) mkn::kul::String::REPLACE_ALL(version, ".", mkn::kul::Dir::SEP());
      write_cache_version(depName, version, type);

      auto name = depName;
      if (MKN_REP_NAME_DOT) mkn::kul::String::REPLACE_ALL(name, ".", mkn::kul::Dir::SEP());
      d = mkn::kul::Dir::JOIN(d, mkn::kul::Dir::JOIN(name, version));
    } catch (mkn::kul::Exception const& e) {
      KERR << e.debug();
    }
  }
  return mkn::kul::Dir(d);
}

void maiken::Application::popDepOrMod(std::vector<schema::Mod> const& specs,
                                      std::vector<Application*>& vec, bool module, bool with,
                                      std::optional<std::string> const& self)
    KTHROW(mkn::kul::Exception) {
  MKN_KUL_DBG_FUNC_ENTER;

  auto setApp = [&](Application& app, schema::Mod const& spec) {
    if (spec.scm) app.scr = Properties::RESOLVE(*this, *spec.scm);
    if (spec.version) app.scv = Properties::RESOLVE(*this, *spec.version);
    if (module) {
      if (spec.init) this->modInit(&app, *spec.init);
      if (spec.compile) this->modCompile(&app, *spec.compile);
      if (spec.link) this->modLink(&app, *spec.link);
      if (spec.test) this->modTest(&app, *spec.test);
      if (spec.pack) this->modPack(&app, *spec.pack);
      app.isMod = 1;
    }
  };
  std::vector<std::pair<std::string, std::string>> apps;
  auto lam = [&](auto const& depOrMod) {
    mkn::kul::Dir const& projectDir = resolveDepOrModDirectory(depOrMod, module);
    bool f = false;
    for (Application const* ap : vec)
      if (projectDir == ap->project().dir() && p == ap->p) return;

    maiken::Project const& c(*maiken::Projects::INSTANCE().getOrCreate(projectDir));

    auto withoutThis = [=](std::string const& name, std::string const& pro) {
      for (auto const& wo : AppVars::INSTANCE().withoutParsed()) {
        mkn::kul::hash::set::String profiles;
        std::string proName(wo);
        auto lb(wo.find("["));
        auto rb(wo.find("]"));
        if (lb != std::string::npos) {
          if (rb == std::string::npos || rb < lb) KEXIT(1, "Invalid -t argument format provided");
          std::string profile = proName.substr(lb + 1, rb - lb - 1);
          for (auto const& pr : mkn::kul::String::SPLIT(profile, ",")) profiles.insert(pr);
          proName = proName.substr(0, lb);
        }
        if (name == proName) {
          if (pro.empty() && profiles.count("@")) return true;
          if (profiles.count(pro)) return true;
        }
      }
      return false;
    };

    if (depOrMod.profile) {
      for (auto p : mkn::kul::String::SPLIT(Properties::RESOLVE(*this, *depOrMod.profile), ' ')) {
        if (p.empty()) continue;
        f = 0;
        if (p == "@")
          p = "";
        else
          f = std::any_of(c.schema().profile.begin(), c.schema().profile.end(),
                          [&](auto const& profile) { return profile.name == p; });

        if (!f && !p.empty())
          KEXIT(1, "profile does not exist\n" + p + "\n" + project().dir().path());

        if (!module && (depOrMod.name && withoutThis(*depOrMod.name, p))) continue;
        auto* app = Applications::INSTANCE().getOrCreate(c, p, 0);
        if (!with && !module) app->par = this;
        setApp(*app, depOrMod);
        vec.push_back(app);
        app->addRDep(this);
        apps.push_back(std::make_pair(app->project().dir().path(), app->p));
      }
    } else {
      if (!module && (depOrMod.name && withoutThis(*depOrMod.name, ""))) return;
      auto* app = Applications::INSTANCE().getOrCreate(c, "", 0);
      if (!with && !module) app->par = this;
      setApp(*app, depOrMod);
      vec.push_back(app);
      app->addRDep(this);
      apps.push_back(std::make_pair(app->project().dir().path(), app->p));
    }
  };

  for (auto const& depOrMod : specs) lam(depOrMod);

  if (!module && self)
    for (auto const& split : mkn::kul::String::SPLIT(Properties::RESOLVE(*this, *self), ' ')) {
      auto* app = Applications::INSTANCE().getOrCreate(project(), split);
      app->par = this;
      app->scr = scr;
      vec.push_back(app);
      app->addRDep(this);
      apps.push_back(std::make_pair(app->project().dir().path(), app->p));
    }

  cyclicCheck(apps);

  auto cmds = maiken::AppVars::INSTANCE().commands();
  for (auto* ap : vec) {
    auto& app(*ap);
    if (app.buildDir().path().empty()) {
      mkn::kul::os::PushDir pushd(app.project().dir());
      if (auto const& scm = app.project().schema().scm) app.scr = Properties::RESOLVE(app, *scm);
      if (auto const& bin = app.project().schema().bin) app.bin = Properties::RESOLVE(app, *bin);
      if (module) app.ro = false;
      app.setup();
      if (app.sources().size()) app.buildDir().mk();
    }
    auto const& lib_dir = app.inst ? app.inst : app.buildDir();
    std::string _path(lib_dir.is() ? lib_dir.real() : lib_dir.path());  // not made yet: as named
    if (app.sources().size() &&
        std::find(app.paths.begin(), app.paths.end(), _path) == app.paths.end())
      app.paths.push_back(_path);
  }
}
