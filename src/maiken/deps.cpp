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

#include "maiken/deps.hpp"

#include "maiken/app.hpp"
#include "maiken/defs.hpp"
#include "maiken/git/git.hpp"
#include "maiken/global.hpp"
#include "maiken/project.hpp"
#include "maiken/property.hpp"
#include "maiken/scm.hpp"
#include "mkn/kul/bon/yaml.hpp"
#include "mkn/kul/dbg.hpp"
#include "mkn/kul/defs.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/io.hpp"
#include "mkn/kul/log.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/proc.hpp"
#include "mkn/kul/scm.hpp"
#include "mkn/kul/string.hpp"
#include "yaml-cpp/yaml.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

void maiken::deps::detail::include_dependency(std::string const& s, std::string const& p,
                                              mkn::kul::hash::set::String& include) {
  if (s == "+") {
    include.insert(s);
  } else {
    for (auto profile : mkn::kul::String::SPLIT(p, ' ')) {
      std::stringstream ss;
      ss << s << "[" << profile << "]";
      include.insert(ss.str());
    }
  }
}

void maiken::deps::parse_dependency_string(std::string s, mkn::kul::hash::set::String& include) {
  mkn::kul::String::REPLACE_ALL(s, " ", "");
  std::stringstream dep, pro;
  bool lB = 0, rB = 0;
  for (auto const& c : s) {
    if (c == '[' && (lB || rB))
      KEXIT(1, MKN_ERR_SQRBRKT_MISMATCH_DEP_CLI);
    else if (c == '[' && !lB) {
      if (dep.str().empty()) KEXIT(1, MKN_ERR_INVALID_DEP_CLI);
      lB = 1;
    } else if (c == ']') {
      if (pro.str().empty()) KEXIT(1, MKN_ERR_INVALID_DEP_CLI);
      lB = 0, rB = 1;
      detail::include_dependency(dep.str(), pro.str(), include);
      pro.str(std::string());
      dep.str(std::string());
    } else if (c == ',') {
      if (lB) {
        detail::include_dependency(dep.str(), pro.str(), include);
        pro.str(std::string());
      } else if (rB) {
        rB = 0;
      } else {
        detail::include_dependency(dep.str(), "@", include);
        dep.str(std::string());
      }
    } else {
      if (rB) KEXIT(1, "dependency: [profile] comes last, after #version and &path\n" + s);
      if (!lB)
        dep << c;
      else
        pro << c;
    }
  }
  if (!rB) detail::include_dependency(dep.str(), "@", include);
  if (lB) KEXIT(1, MKN_ERR_SQRBRKT_MISMATCH_DEP_CLI);
}

void maiken::deps::fetch(Application const& app, schema::Dep const& spec,
                         mkn::kul::Dir const& depOrMod, bool const module) {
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
  mkn::kul::os::PushDir project_pushd(app.project().dir());
  std::string const tscr(spec.scm ? Properties::RESOLVE(app, *spec.scm) : *spec.name);
  std::string const v(spec.version ? Properties::RESOLVE(app, *spec.version) : "");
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

std::optional<std::string> maiken::deps::detail::cache_version(std::string const& name,
                                                               std::string const& type) {
  auto const cacheDirName = std::string{".mkn/"} + type + "/ver";
  if (mkn::kul::File const verFile{name, cacheDirName})
    return mkn::kul::io::Reader(verFile.full()).readLine();
  return std::nullopt;
}

void maiken::deps::detail::write_cache_version(std::string const& name, std::string const& version,
                                               std::string const& type) {
  auto const cacheDirName = std::string{".mkn/"} + type + "/ver";
  mkn::kul::File const verFile{name, cacheDirName};
  if (verFile) return;
  verFile.dir().mk();
  mkn::kul::io::Writer(verFile.full()) << version;
}

auto maiken::deps::directory(Application const& app, schema::Dep const& spec, bool const module)
    -> mkn::kul::Dir {
  MKN_KUL_DBG_FUNC_ENTER;

  std::string const type = module ? "mod" : "dep";

  std::string d;
  if (spec.local)
    d = Properties::RESOLVE(app, *spec.local);
  else {
    std::string const depName(Properties::RESOLVE(app, spec.name.value_or("")));
    d = AppVars::INSTANCE().properkeys().at(module ? "MKN_MOD_REPO" : "MKN_REPO");
    try {
      auto resolveSCMBranch = [&]() -> std::string {
        if (spec.version) return Properties::RESOLVE(app, *spec.version);
        if (auto app = Applications::INSTANCE().getOrNullptr(depName))
          return app->project().dir().name();

        if (auto const version = detail::cache_version(depName, type)) return *version;

        return Git::resolveSCMBranch(depName, type);
      };

      std::string version(resolveSCMBranch());
      if (MKN_REP_VERS_DOT) mkn::kul::String::REPLACE_ALL(version, ".", mkn::kul::Dir::SEP());
      detail::write_cache_version(depName, version, type);

      auto name = depName;
      if (MKN_REP_NAME_DOT) mkn::kul::String::REPLACE_ALL(name, ".", mkn::kul::Dir::SEP());
      d = mkn::kul::Dir::JOIN(d, mkn::kul::Dir::JOIN(name, version));
    } catch (mkn::kul::Exception const& e) {
      KERR << e.debug();
    }
  }
  return mkn::kul::Dir(d);
}

void maiken::deps::fetch_if_missing(Application const& app, schema::Dep const& spec,
                                    bool const module) {
  mkn::kul::os::PushDir pushd(mkn::kul::env::CWD());
  mkn::kul::Dir const dir(directory(app, spec, module));
  if (!dir.is()) fetch(app, spec, dir, module);
}

auto maiken::deps::with_specs(Application const& app, std::string const& with_str, bool const dep)
    -> std::vector<With> {
  std::vector<With> specs;
  if (with_str.size()) {
    mkn::kul::hash::set::String withs;
    try {
      parse_dependency_string(with_str, withs);
    } catch (mkn::kul::Exception const& e) {
      if (with_str[0] == '[' && with_str[with_str.size() - 1] == ']')
        withs.insert(app.project().schema().name + with_str);
      else
        KEXIT(1, MKN_ERR_INVALID_WIT_CLI, "\n", e.what());  // and why
    }
    for (auto const& with : withs) specs.push_back(detail::with_spec(app, with, dep));
  }
  return specs;
}

auto maiken::deps::detail::with_spec(Application const& app, std::string const& with,
                                     bool const dep) -> With {
  {
    YAML::Node node;
    std::string proj = Properties::RESOLVE(app, with);
    std::string local /*&*/, profiles, version /*#*/, scm;

    auto const get_between = [&](auto& var, auto lbrak, auto rbrak) {
      auto between = mkn::kul::String::BETWEEN(proj, lbrak, rbrak);
      if (between.found) proj = between.remaining, var = *between.found;
      return !between.error;
    };

    if (!get_between(scm, "(", ")")) KEXIT(1, "Invalid -w - missing right ) bracket");
    if (!node[Constants::STR_SCM]) node[Constants::STR_SCM] = scm;

    if (!get_between(profiles, "[", "]")) KEXIT(1, "Invalid -w - missing right ] bracket");
    mkn::kul::String::REPLACE_ALL(profiles, ",", " ");
    if (!node[Constants::STR_PROFILE]) node[Constants::STR_PROFILE] = profiles;

    auto am = proj.find("&"), ha = proj.find("#");
    if (proj == app.project().schema().name) {
      node[Constants::STR_LOCAL] = ".";
      if (am != std::string::npos || ha != std::string::npos)
        KEXIT(1,
              "-w invalid, current project may not specify version or "
              "location");
    }

    if (am != std::string::npos && ha != std::string::npos)
      if (ha > am) KEXIT(1, "-w invalid, version must before location");

    auto if_set = [&](auto s, auto& v, auto n) {
      if (s != std::string::npos) v = proj.substr(s + 1), proj = proj.substr(0, s), n = v;
    };
    if_set(am, local, node[Constants::STR_LOCAL]);
    if_set(ha, version, node[Constants::STR_VERSION]);

    if (proj.empty() && local.empty() && scm.empty())
      KEXIT(1, "-w invalid, project cannot be deduced");
    if (!proj.empty()) {
      if (scm.empty()) {
        scm = proj;
        node[Constants::STR_SCM] = scm;
      }
      proj = mkn::kul::String::SPLIT(proj, "/").back();
    } else if (proj.empty() && !scm.empty()) {
      proj = mkn::kul::String::SPLIT(scm, "/").back();
    }
    if (!proj.empty()) node[Constants::STR_NAME] = proj;

    With out{schema::Mod{mkn::kul::dao::read<schema::Dep>(node, "-w " + with)},
             {}};  // a dep's keys
    if (!dep && !proj.empty()) {
      mkn::kul::String::REPLACE_ALL(proj, ".", "_");
      std::transform(proj.begin(), proj.end(), proj.begin(), ::toupper);
      out.define = " -DMKN_WITH_" + proj + " ";
    }
    return out;
  }
}

auto maiken::deps::mod_specs(Application const& app, std::string const& mod_str)
    -> std::vector<schema::Mod> {
  std::vector<schema::Mod> specs;
  if (mod_str.size()) {
    mkn::kul::hash::set::String mods;
    std::stringstream ss;
    // { } and an open [ ]: a separator inside either is the spec's (a ] with no [ is a path's)
    size_t lb = 0, rb = 0, ls = 0, rs = 0;
    for (auto& c : mod_str) {
      rb = c == '}' ? rb + 1 : rb;
      lb = c == '{' ? lb + 1 : lb;
      rs = c == ']' && ls > rs ? rs + 1 : rs;
      ls = c == '[' ? ls + 1 : ls;
      if ((c == ',' || c == ' ') && rb == lb && rs == ls) {
        mods.insert(ss.str());
        ss.str(std::string());
        lb = rb = ls = rs = 0;
        continue;
      }
      ss << c;
    }
    if (rb != lb) KEXIT(1, "Invalid -m - inconsistent {} brackets");
    if (ss.str().size()) mods.insert(ss.str());
    for (auto const& mod : mods)
      if (auto spec = detail::mod_spec(app, mod)) specs.push_back(std::move(*spec));
  }
  return specs;
}

auto maiken::deps::detail::mod_spec(Application const& app, std::string mod)
    -> std::optional<schema::Mod> {
  {
    mkn::kul::String::REPLACE_ALL(mod, mkn::kul::os::EOL(), "");
    mkn::kul::String::TRIM(mod);
    if (mod.empty()) return std::nullopt;

    YAML::Node node;

    ProjectInfo pInfo = ProjectInfo::PARSE_LINE(mod);
    auto& [local, profiles, proj, version, scm, curlies] = pInfo;

    if (!node[Constants::STR_SCM] && scm.size()) node[Constants::STR_SCM] = scm;
    if (!node[Constants::STR_PROFILE] && profiles.size()) node[Constants::STR_PROFILE] = profiles;

    {
      auto const am = proj.find("&"), ha = proj.find("#");
      if (proj == app.project().schema().name) {
        node[Constants::STR_LOCAL] = ".";
        if (am != std::string::npos || ha != std::string::npos)
          KEXIT(1,
                "-m invalid, current project may not specify version or "
                "location");
      }

      auto const if_set = [&](auto& v, auto n) {
        if (v.size()) n = v;
      };
      if_set(local, node[Constants::STR_LOCAL]);
      if_set(version, node[Constants::STR_VERSION]);
    }

    if (proj.empty() && local.empty() && scm.empty())
      KEXIT(1, "-m invalid, project cannot be deduced");
    if (!proj.empty()) {
      if (scm.empty()) {
        scm = proj;
        node[Constants::STR_SCM] = scm;
      }
      proj = mkn::kul::String::SPLIT(proj, "/").back();
    } else if (proj.empty() && !scm.empty()) {
      proj = mkn::kul::String::SPLIT(scm, "/").back();
    }
    if (!proj.empty()) node[Constants::STR_NAME] = proj;

    if (curlies.size())
      for (auto const p : mkn::kul::bon::from("{" + curlies + "}")) node[p.first] = p.second;

    return mkn::kul::dao::read<schema::Mod>(node, "-m " + mod);
  }
}
