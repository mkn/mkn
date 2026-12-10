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

// fan: a project's test directories as projects of their own. The parent lists them
//  (fan: <dir>), a child profile links its parent profile back (parent: <dir>[profile]). The
//  parent is an Application set up by the normal code in its own directory; the child takes its
//  resolved settings (dependencies, includes, arguments, libraries), never its files (sources,
//  main:, test:), so a child's tests build against what the parent's do.

#include "maiken/app.hpp"
#include "maiken/defs.hpp"
#include "maiken/project.hpp"
#include "maiken/property.hpp"
#include "maiken/query.hpp"
#include "maiken/schema.hpp"
#include "mkn/kul/log.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/string.hpp"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace maiken {
namespace {

// "dir[profile]": a parent in another file, "@" (or nothing) its top level
std::optional<std::pair<std::string, std::string>> fan_link(std::string const& s) {
  auto const open = s.rfind('[');
  if (open == std::string::npos || s.empty() || s.back() != ']') return std::nullopt;
  auto profile = s.substr(open + 1, s.size() - open - 2);
  return std::make_pair(s.substr(0, open), profile == "@" ? std::string{} : profile);
}

std::string profile_name(std::string const& p) { return p.empty() ? "@" : p; }

// a path as written in `base`'s file: relative to it unless absolute
mkn::kul::Dir dir_in(std::string const& s, mkn::kul::Dir const& base) {
  return std::filesystem::path(s).is_absolute() ? mkn::kul::Dir{s} : mkn::kul::Dir{s, base};
}

template <typename T>
void add_missing(std::vector<T>& to, std::vector<T> const& from) {
  for (auto const& v : from)
    if (std::find(to.begin(), to.end(), v) == to.end()) to.push_back(v);
}

}  // namespace
}  // namespace maiken

std::string maiken::Application::inFileParent(schema::text const& parent) const {
  if (!parent) return "";
  auto resolved = Properties::RESOLVE(*this, *parent);
  return fan_link(resolved) ? "" : resolved;
}

std::vector<std::string> maiken::Application::fanDirs() const {
  std::vector<std::string> dirs;
  for (auto const* keys : profileKeys())
    if (keys->fan)
      for (auto const& line : mkn::kul::String::LINES(*keys->fan))
        for (auto const& s : split_paths(Properties::RESOLVE(*this, line))) {
          auto const d = dir_in(s, project().dir());
          if (!d) KEXIT(1, "fan: directory does not exist: " + d.path() + "\n" + project().file());
          if (std::find(dirs.begin(), dirs.end(), d.real()) == dirs.end()) dirs.push_back(d.real());
        }
  return dirs;
}

maiken::Application const& maiken::Application::fanTop() const {
  return fan ? fan->fanTop() : *this;
}

void maiken::Application::setFanParent() {
  schema::Keys const* last = nullptr;  // the end of this file's chain: the only one linking out
  for (auto const* keys : profileKeys()) last = keys;
  if (!last || !last->parent) return;
  auto const link = fan_link(Properties::RESOLVE(*this, *last->parent));
  if (!link) return;

  auto const dir = dir_in(link->first, project().dir());
  if (!dir) KEXIT(1, "parent: directory does not exist: " + dir.path() + "\n" + project().file());
  if (dir.real() == project().dir().real())
    KEXIT(1, "parent: " + link->first +
                 "[...] is this project's own directory, name the profile "
                 "alone\n" +
                 project().file());
  auto const& proj = *Projects::INSTANCE().getOrCreate(dir);
  if (!link->second.empty()) {
    auto const& profiles = proj.schema().profile;
    if (std::none_of(profiles.begin(), profiles.end(),
                     [&](auto const& pr) { return pr.name == link->second; }))
      KEXIT(1, "parent: profile not found: " + link->second + " in " + proj.file() + "\n" +
                   project().file());
  }

  fan = Applications::INSTANCE().getOrCreate(proj, link->second);  // set up, in its directory
  // one still being set up is on the way here, as a parent: or a dependency: a cycle
  if (!fan->ready)
    KEXIT(1, "parent: cycle at " + proj.file() + "[" + profile_name(link->second) + "]\n" +
                 project().file());

  auto const dirs = fan->fanDirs();  // both ends: the parent lists this directory
  if (std::find(dirs.begin(), dirs.end(), project().dir().real()) == dirs.end())
    KEXIT(1, "parent: " + proj.file() + "[" + profile_name(link->second) +
                 "] has no fan: entry for " + project().dir().real());

  // over the settings' and super:'s, under this file's own
  auto const& own = project().schema().property;
  for (auto const& [k, v] : fan->properties())
    if (k != "MKN_ROOT" &&
        std::none_of(own.begin(), own.end(), [&](auto const& o) { return o.first == k; }))
      ps[k] = v;
}

void maiken::Application::inheritFanParent() {
  if (!fan) return;
  auto const& pa = *fan;
  arg += pa.arg;
  lnk += pa.lnk;
  for (auto const& c : pa.cArg) cArg[c.first] = cArg[c.first] + c.second;
  for (auto const& c : pa.cLnk) cLnk[c.first] = cLnk[c.first] + c.second;
  add_missing(pubArgs, pa.pubArgs);
  for (auto const& c : pa.cPubArgs) add_missing(cPubArgs[c.first], c.second);
  add_missing(paths, pa.paths);
  add_missing(libs, pa.libs);
  for (auto const& inc : pa.incs)
    if (std::none_of(incs.begin(), incs.end(), [&](auto const& i) { return i.first == inc.first; }))
      incs.push_back(inc);
  std::unordered_set<std::string> own_evs;  // the parent's entries in order, as it applies them
  for (auto const& e : evs) own_evs.insert(e.name());
  for (auto const& ev : pa.evs)
    if (!own_evs.count(ev.name())) evs.push_back(ev);
  for (auto* const d : pa.deps)
    if (std::find(deps.begin(), deps.end(), d) == deps.end()) {
      deps.push_back(d);
      d->addRDep(this);  // a prebuilt dependency's paths reach its revendencies
    }
  add_missing(modDeps, pa.modDeps);
  for (auto const m : {&Application::modIArgs, &Application::modCArgs, &Application::modLArgs,
                       &Application::modTArgs, &Application::modPArgs})
    for (auto const& e : pa.*m) (this->*m).emplace(e.first, e.second);

  // bin/@/<path from the top project>/<profile>: never in the source tree, the same from any -C
  auto const& top = fanTop();
  auto const rel = std::filesystem::path(project().dir().real())
                       .lexically_relative(std::filesystem::path(top.project().dir().real()));
  if (rel.empty() || *rel.begin() == "..")
    KEXIT(1, "fan: " + project().dir().real() + " is not under " + top.project().dir().real());
  bd = mkn::kul::Dir(top.project().dir().join(
      mkn::kul::Dir::JOIN(mkn::kul::Dir::JOIN(STR_BIN, "@"),
                          mkn::kul::Dir::JOIN(rel.generic_string(), p.empty() ? STR_BUILD : p))));
}

std::vector<maiken::Application*> maiken::Application::FAN_CHILDREN(
    std::vector<Application*> const& roots) {
  std::vector<Application*> children;
  std::unordered_set<Application const*> seen(roots.begin(), roots.end());
  std::function<void(Application&)> fan_out = [&](Application& app) {
    std::vector<std::string> profiles{"@"};  // the listing file's, for a stale entry
    for (auto const& pr : app.project().schema().profile) profiles.push_back(pr.name);
    for (auto const& dir : app.fanDirs()) {
      auto const& proj = *Projects::INSTANCE().getOrCreate(mkn::kul::Dir{dir});
      bool any = 0;
      auto const consider = [&](schema::Keys const& k, std::string const& name) {
        if (!k.parent) return;
        Application* child = nullptr;
        std::optional<std::pair<std::string, std::string>> link;  // directory, profile
        if (k.parent->find("${") != std::string::npos) {          // as the child resolves it
          child = Applications::INSTANCE().getOrCreate(proj, name);
          if (!child->fan || !child->inFileParent(k.parent).empty()) return;
          link.emplace(child->fan->project().dir().real(), child->fan->p);
        } else if ((link = fan_link(*k.parent))) {
          auto const to = dir_in(link->first, proj.dir());
          if (!to) return;
          link->first = to.real();
        } else
          return;
        if (link->first != app.project().dir().real()) return;
        any |= std::find(profiles.begin(), profiles.end(), profile_name(link->second)) !=
               profiles.end();
        if (link->second != app.p) return;
        if (!child) child = Applications::INSTANCE().getOrCreate(proj, name);
        if (child->fan != &app) return;  // linked through another in-file parent: that one's
        if (!seen.insert(child).second) return;
        children.push_back(child);
        fan_out(*child);
      };
      consider(proj.schema(), "");
      for (auto const& pr : proj.schema().profile) consider(pr, pr.name);
      if (!any)
        KEXIT(1, "fan: " + dir + " has no profile with parent: linking " + app.project().file());
    }
  };
  for (auto* root : roots) fan_out(*root);
  return children;
}
