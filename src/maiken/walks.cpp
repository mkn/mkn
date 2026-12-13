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
#include "maiken/defs.hpp"
#include "maiken/property.hpp"
#include "mkn/kul/generator.hpp"
#include "mkn/kul/yaml/query.hpp"
#include "yaml-cpp/yaml.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

mkn::kul::Generator<YAML::Node> maiken::Application::profileNodes() const {
  auto const& root = project().root();
  std::vector<YAML::Node> nodes;
  if (root[STR_PROFILE])
    for (auto const& n : root[STR_PROFILE]) nodes.push_back(n);
  auto const parent = [this](YAML::Node const& n) {
    return n[STR_PARENT] ? Properties::RESOLVE(*this, n[STR_PARENT].Scalar()) : std::string{};
  };
  auto name = p;  // the top level first (it has no name: if walked), then its parent: chain
  if (p.empty()) {
    co_yield root;
    name = parent(root);
  }
  if (name.empty()) co_return;
  for (auto const& n : mkn::kul::yaml::chain(nodes, name, STR_NAME, parent)) co_yield n;
}

mkn::kul::Generator<maiken::Application*> maiken::Application::dependencyWalk(
    Walk const walk) const {
  if (walk == Walk::top_down)
    for (auto* const dep : deps) co_yield dep;
  else
    for (auto dep = deps.rbegin(); dep != deps.rend(); ++dep) co_yield *dep;
}

mkn::kul::Generator<maiken::schema::Keys const*> maiken::Application::profileKeys() const {
  auto const& file = project().schema();
  std::vector<std::pair<std::string const*, schema::Keys const*>> keys;  // name, keys
  if (p.empty()) keys.emplace_back(&file.name, &file);
  for (auto const& profile : file.profile) keys.emplace_back(&profile.name, &profile);
  // preSetupValidation has refused a missing parent or a cycle
  for (auto name = p.empty() ? file.name : p; !name.empty();) {
    auto const it =
        std::find_if(keys.begin(), keys.end(), [&](auto const& k) { return *k.first == name; });
    if (it == keys.end()) co_return;
    co_yield it->second;
    name = it->second->parent ? Properties::RESOLVE(*this, *it->second->parent) : std::string{};
  }
}
