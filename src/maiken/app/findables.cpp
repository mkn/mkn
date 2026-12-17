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
#include "maiken/app.hpp"
#include "maiken/property.hpp"
#include "maiken/global.hpp"
#include "maiken/settings.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
void add_found(std::vector<std::string>& to, std::string const& dir) {
  if (std::find(to.begin(), to.end(), dir) == to.end()) to.push_back(dir);
}
}  // namespace

// its walk parent's finds (that parent's first, its own parents' first): a dependency or a
//  module with a walk parent gets them so, as a root or a walked project does through findables()
void maiken::Application::inheritFinds(bool const provisional) {
  if (fin) return;
  if (!provisional) fin = 1;
  if (!wp) return;
  wp->findables(provisional);
  for (auto const& inc : wp->found_incs) {
    addInclude(inc);
    add_found(found_incs, inc);
  }
  for (auto const& path : wp->found_paths) {
    addLibpath(path);
    add_found(found_paths, path);
  }
}

// after buildDepVec (its libraries complete): the walk parents' first, named ones too (-C), their
//  finds inherited; then its own, in its directory (relative find: lines)
void maiken::Application::findables(bool const provisional) {
  if (fnd) return;
  if (!provisional) fnd = 1;
  inheritFinds(provisional);
  auto const found_inc = [&](std::string const& dir) {
    addInclude(dir);
    add_found(found_incs, dir);
  };
  auto const found_path = [&](std::string const& dir) {
    addLibpath(dir);
    add_found(found_paths, dir);
  };
  mkn::kul::os::PushDir pushd(project().dir().real());

  auto try_find_file = [&](auto const& k, [[maybe_unused]] auto const& l,
                           std::vector<std::string> const ts,
                           auto const& lines) -> std::optional<mkn::kul::File> {
    for (auto const& line : lines) {
      auto const resolved = Properties::RESOLVE(*this, line);
      for (auto const& type : ts)
        if (auto file = mkn::kul::File(k + type, resolved); file.is()) return file;
    }

    return std::nullopt;
  };

  auto const incs = [&](auto const& k, auto const& l, auto const& lines) {
    if (auto const file = try_find_file(k, l, {".h", ".hpp"}, lines)) found_inc(file->dir().real());
  };
  auto const libs = [&](auto const& k, auto const& l, auto const& lines) {
    auto const prefix = AppVars::INSTANCE().envVar("MKN_LIB_PRE");
    auto const type = AppVars::INSTANCE().envVar("MKN_LIB_EXT");
    if (auto const file = try_find_file(prefix + k, prefix + l, {type}, lines))
      found_path(file->dir().real());
  };

  auto const& findables = Settings::INSTANCE().findables();

  for (auto const& [k, v] : findables)
    for (auto const& l : libraries()) {
      if (l.starts_with(k)) {
        if (v.count("inc")) incs(k, l, v["inc"]);
        if (v.count("lib")) libs(k, l, v["lib"]);
      }
    }
}
