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
#include "maiken/deps.hpp"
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
    mkn::kul::Dir const& projectDir = deps::directory(*this, depOrMod, module);
    bool f = false;
    // once per checkout and profile asked: the entry already in vec, if any
    auto const added = [&](std::string const& profile) -> Application* {
      auto const it = std::find_if(vec.begin(), vec.end(), [&](Application const* ap) {
        return projectDir.real() == ap->project().dir().real() && profile == ap->p;
      });
      return it == vec.end() ? nullptr : *it;
    };
    // a module asked again: its phases' arguments still added (the first of each phase kept)
    auto const again = [&](Application* const app) {
      if (app && module) setApp(*app, depOrMod);
      return app != nullptr;
    };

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
      for (auto p : mkn::kul::String::WORDS(Properties::RESOLVE(*this, *depOrMod.profile))) {
        if (p.empty()) continue;
        f = 0;
        if (p == "@")
          p = "";
        else
          f = std::any_of(c.schema().profile.begin(), c.schema().profile.end(),
                          [&](auto const& profile) { return profile.name == p; });

        if (!f && !p.empty())
          KEXIT(1, "profile does not exist\n" + p + "\n" + project().dir().path());
        if (again(added(p))) continue;

        if (!module && (depOrMod.name && withoutThis(*depOrMod.name, p))) continue;
        auto* app = Applications::INSTANCE().getOrCreate(c, p, 0);
        if (!with && !module) app->par = this;
        setApp(*app, depOrMod);
        vec.push_back(app);
        app->addRDep(this);
        apps.push_back(std::make_pair(app->project().dir().path(), app->p));
      }
    } else {
      if (again(added(""))) return;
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
    for (auto const& split : mkn::kul::String::WORDS(Properties::RESOLVE(*this, *self))) {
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
    if (app.sources().size()) app.paths.push_back(_path);
  }
}
