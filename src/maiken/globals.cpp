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
#include "mkn/kul/env.hpp"
#include "maiken/global.hpp"
#include "maiken/property.hpp"
#include "maiken/settings.hpp"
#include "mkn/kul/defs.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/time.hpp"
#include "yaml-cpp/yaml.h"

#include <algorithm>
#include <ctime>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>

namespace maiken {
std::shared_ptr<AppVars> AppVars::instance;
}

maiken::AppVars::AppVars() {
  // fixed built-ins (Properties::FIXED), and the names a project or settings file can override,
  //  defaulting to them
  pks["mkn.sys.os"] = pks["OS"] = MKN_KUL_STR(MKN_KUL_OS);
  pks["mkn.sys.arch"] = pks["ARCH"] = mkn::kul::env::GET("MKN_ARCH", "x86_64");
  pks["mkn.user.home"] = pks["HOME"] = mkn::kul::user::home().string();
  pks["mkn.user.maiken"] = pks["MKN_HOME"] = mkn::kul::user::home(STR_MAIKEN).string();
  pks["mkn.user.repo"] = pks["MKN_REPO"] = (mkn::kul::user::home(STR_MAIKEN) / STR_REPO).string();
  pks["mkn.user.mod_repo"] = pks["MKN_MOD_REPO"] =
      (mkn::kul::user::home(STR_MAIKEN) / STR_MOD_REPO).string();

  pks["DATETIME"] = mkn::kul::DateTime::NOW();
  pks["TIMESTAMP"] = std::time(NULL);

  std::string ext, pre;
#if MKN_KUL_IS_WIN
  evs["MKN_OBJ"] = "obj", ext = ".dll", pre = "";
#else
  evs["MKN_OBJ"] = "o", ext = ".so", pre = "lib";
#endif

  evs["MKN_LIB_EXT"] = ext;
  evs["MKN_LIB_PRE"] = pre;

  auto check_set = [&](std::string const key) {
    auto cstr = key.c_str();
    if (mkn::kul::env::EXISTS(cstr)) evs[key] = mkn::kul::env::GET(cstr);
  };
  check_set("MKN_OBJ");
  check_set("MKN_LIB_EXT");
  check_set("MKN_LIB_PRE");
}

void maiken::AppVars::REPOS(Settings const& settings) {
  auto& pks = AppVars::INSTANCE().pks;
  // where dependencies and modules are: the first local: entry of the settings chain, else the
  //  fixed default; a property of the same name changes only what ${MKN_REPO} gives
  pks["MKN_REPO"] = settings.local_dep_repo().value_or(pks.at("mkn.user.repo"));
  pks["MKN_MOD_REPO"] = settings.local_mod_repo().value_or(pks.at("mkn.user.mod_repo"));
}

void maiken::AppVars::POST_CONSTRUCT() {
  auto const& settings = Settings::INSTANCE();
  REPOS(settings);
  BIN_PROPERTIES(settings, /*resolved=*/false);
}

void maiken::AppVars::BIN_PROPERTIES(Settings const& settings, bool const resolved) {
  auto& pks = AppVars::INSTANCE().pks;
  // prebuilt binaries are matched against mkn.bin.key and used for every dependency with
  //  mkn.with.bin, see prebuilt.cpp; settings' property: can set them, MKN_WITH_BIN overrides
  //  mkn.with.bin (e.g. one env: line in a CI workflow), -X overrides both
  //  The settings file's own value over its super: files' (resolved when loaded, their own over
  //  their super: files'), one using its own name extending theirs or the built-in value. Before
  //  the file's own are resolved (resolved: false), one of them only extended; after, as resolved
  auto const& ps = settings.properties();
  for (auto const* const k : {"mkn.bin.key", "mkn.with.bin"}) {
    auto const& own = settings.schema().property;
    if (auto const it =
            std::find_if(own.begin(), own.end(), [&](auto const& e) { return e.first == k; });
        it != own.end())
      pks[k] = resolved ? ps.at(k) : Properties::EXTEND(k, it->second, ps, settings.file());
    else if (ps.count(k))
      pks[k] = ps.at(k);
    else
      pks[k] = *Properties::BUILTIN(k);
  }
  if (mkn::kul::env::EXISTS("MKN_WITH_BIN"))
    pks["mkn.with.bin"] = mkn::kul::env::GET("MKN_WITH_BIN");
  for (auto const* const k : {"mkn.bin.key", "mkn.with.bin"})
    if (auto const& xps = AppVars::INSTANCE().settingsProperties(); xps.count(k))
      pks[k] = xps.at(k);
}
