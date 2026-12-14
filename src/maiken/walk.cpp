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

// walk: a project's test directories as projects of their own, found like python packages. A
//  profile lists directories to walk (walk: tst); every mkn file below them without name: is a
//  walked project, its parent the nearest directory above it with a mkn file (named after it and
//  its path from there, dotted; its super: by default). It is built with its parent's profile of
//  the same name (-p test builds the walked projects against test, -p test_gpu against that),
//  taking the parent's resolved settings (dependencies, includes, arguments, libraries), never
//  its files (sources, main:, test:): its tests build against what the parent's do.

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
#include <string>
#include <unordered_set>
#include <vector>

namespace maiken {
namespace {

std::string profile_name(std::string const& p) { return p.empty() ? "@" : p; }

bool has_mkn_file(std::filesystem::path const& d) {
  return Projects::FILE_IN(mkn::kul::Dir{d.string()}).has_value();
}

template <typename T>
void add_missing(std::vector<T>& to, std::vector<T> const& from) {
  for (auto const& v : from)
    if (std::find(to.begin(), to.end(), v) == to.end()) to.push_back(v);
}

}  // namespace
}  // namespace maiken

std::vector<std::string> maiken::Application::walkDirs() const {
  std::vector<std::string> dirs;
  for (auto const* keys : profileKeys())
    if (keys->walk)
      for (auto const& line : mkn::kul::String::LINES(*keys->walk))
        for (auto const& s : mkn::kul::String::WORDS(Properties::RESOLVE(*this, line))) {
          auto const d = std::filesystem::path(s).is_absolute() ? mkn::kul::Dir{s}
                                                                : mkn::kul::Dir{s, project().dir()};
          if (!d) KEXIT(1, "walk: directory does not exist: " + d.path() + "\n" + project().file());
          if (std::find(dirs.begin(), dirs.end(), d.real()) == dirs.end()) dirs.push_back(d.real());
        }
  return dirs;
}

maiken::Application const& maiken::Application::walkTop() const {
  return wp ? wp->walkTop() : *this;
}

void maiken::Application::setWalkParent() {
  if (project().parentDir().empty()) return;
  auto const& proj = *Projects::INSTANCE().getOrCreate(mkn::kul::Dir{project().parentDir()});
  auto const& profiles = proj.schema().profile;
  if (!wpp.empty() && proj.parentDir().empty() &&
      std::none_of(profiles.begin(), profiles.end(),
                   [&](auto const& pr) { return pr.name == wpp; }))
    KEXIT(1, "walked: profile not found: " + wpp + " in " + proj.file() + "\n" + project().file());

  wp = Applications::INSTANCE().getOrCreate(proj, wpp);  // set up, in its directory
  // one still being set up is on the way here, as a dependency: a cycle
  if (!wp->ready)
    KEXIT(1,
          "walked: cycle at " + proj.file() + "[" + profile_name(wpp) + "]\n" + project().file());
}

// a walked project's file is in its parents' checkout: they update (the top first) and reload
//  before it reads its own file or theirs, -C <dir> as from the root. Each checkout once
void maiken::Application::updateWalkParents(bool const& f) {
  if (project().parentDir().empty()) return;
  auto& parent = *Applications::INSTANCE().getOrCreate(
      *Projects::INSTANCE().getOrCreate(mkn::kul::Dir{project().parentDir()}), "",
      /*setup=*/false);
  parent.updateWalkParents(f);
  {
    mkn::kul::os::PushDir pushd(parent.project().dir().real());
    parent.scmUpdate(f);
  }
  Projects::INSTANCE().reload(parent.project());
}

void maiken::Application::inheritWalkParent() {
  if (!wp) return;
  {  // the parent's lib: found includes and paths first, in its directory (relative find: lines)
    mkn::kul::os::PushDir pushd(wp->project().dir().real());
    wp->findables();
  }
  auto const& pa = *wp;
  arg += pa.arg;
  lnk += pa.lnk;
  for (auto const& c : pa.cArg) cArg[c.first] = cArg[c.first] + c.second;
  for (auto const& c : pa.cLnk) cLnk[c.first] = cLnk[c.first] + c.second;
  add_missing(pubArgs, pa.pubArgs);
  for (auto const& c : pa.cPubArgs) add_missing(cPubArgs[c.first], c.second);
  for (auto const& path : pa.paths) paths.push_back(path);  // once each (unique)
  // the parent's sequence as it is: repeats give static archives their link order (A B A)
  for (auto const& lib : pa.libs) libs.push_back(lib);
  for (auto const& inc : pa.incs) incs.push_back(inc);  // once each, public if either is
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
  auto const& top = walkTop();
  auto const rel = std::filesystem::path(project().dir().real())
                       .lexically_relative(std::filesystem::path(top.project().dir().real()));
  bd = mkn::kul::Dir(top.project().dir().join(mkn::kul::Dir::JOIN(
      mkn::kul::Dir::JOIN(STR_BIN, "@"),
      mkn::kul::Dir::JOIN(rel.generic_string(), wpp.empty() ? STR_BUILD : wpp))));
}

std::vector<maiken::Application*> maiken::Application::WALKED(
    std::vector<Application*> const& roots) {
  std::vector<Application*> walked;
  std::unordered_set<Application const*> seen(roots.begin(), roots.end());
  for (auto* root : roots) {
    // a directory's walked project, then its subdirectories' in order; not into another named one
    std::function<void(std::filesystem::path const&)> walk = [&](auto const& dir) {
      if (has_mkn_file(dir)) {
        auto const& proj = *Projects::INSTANCE().getOrCreate(mkn::kul::Dir{dir.string()});
        if (!proj.parentDir().empty()) {
          if (auto* app = Applications::INSTANCE().getOrCreate(proj, root->p);
              seen.insert(app).second)
            walked.push_back(app);
        } else if (proj.dir().real() != root->project().dir().real())
          return;  // named: a project of its own
      }
      std::vector<std::filesystem::path> subs;
      for (auto const& e : std::filesystem::directory_iterator(dir))
        if (e.is_directory() && !e.is_symlink() && e.path().filename().string()[0] != '.')
          subs.push_back(e.path());  // not a link: one back up would never end
      std::sort(subs.begin(), subs.end());
      for (auto const& sub : subs) walk(sub);
    };
    for (auto const& dir : root->walkDirs()) walk(dir);
  }
  return walked;
}
