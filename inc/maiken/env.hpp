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
#ifndef MAIKEN_ENV_HPP
#define MAIKEN_ENV_HPP

#include "mkn/kul/env.hpp"

#include "maiken/property.hpp"
#include "maiken/defs.hpp"
#include "maiken/schema.hpp"
#include "mkn/kul/dao/yaml.hpp"
#include "mkn/kul/string.hpp"
#include "yaml-cpp/yaml.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <optional>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace maiken {

// env: entries, a list or one per line of a scalar
inline std::vector<schema::EnvEntry> ENV_ENTRIES(std::optional<schema::EnvList> const& env) {
  if (!env) return {};
  if (auto const* lines = std::get_if<1>(&*env))
    return std::vector<schema::EnvEntry>(lines->begin(), lines->end());
  return std::get<0>(*env);
}

// a settings file's env:, read as a project file's
inline std::vector<schema::EnvEntry> ENV_ENTRIES(YAML::Node const& env, std::string const& where) {
  if (!env) return {};
  return ENV_ENTRIES(mkn::kul::dao::read<schema::EnvList>(env, where + ".env"));
}

// NAME and value of NAME=value (= escaped with \ in either)
inline std::pair<std::string, std::string> ENV_SPLIT(std::string const& line) {
  auto const bits = mkn::kul::String::ESC_SPLIT(line, '=');
  std::string value = bits.size() > 1 ? bits[1] : "";
  for (std::size_t i = 2; i < bits.size(); ++i) value += "=" + bits[i];
  return {bits[0], value};
}

// the variable an env: entry sets, NAME=value or name:
inline std::string ENV_NAME(schema::EnvEntry const& entry) {
  auto const* line = std::get_if<std::string>(&entry);
  auto name = line ? ENV_SPLIT(*line).first : std::get<schema::Env>(entry).name;
  mkn::kul::String::TRIM(name);
#if defined(_WIN32)
  std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
    return static_cast<char>(std::toupper(c));
  });  // Path is PATH
#endif
  return name;
}

// true if an env: entry builds on its variable's value before it: mode prepend (the default) or
//  append, or NAME=value using $NAME or ${NAME}; else it replaces it
inline bool ENV_EXTENDS(schema::EnvEntry const& entry) {
  if (auto const* env = std::get_if<schema::Env>(&entry))
    return !env->mode || *env->mode != Constants::STR_REPLACE;
  auto const& line = std::get<std::string>(entry);
  if (mkn::kul::String::ESC_SPLIT(line, '=').size() < 2) return false;
  auto const [name, value] = ENV_SPLIT(line);
  if (Properties::FIND_UNESCAPED(value, "${" + name + "}") != std::string::npos) return true;
  auto const ref = "$" + name;  // the whole name: $NAME, not $NAME_X
  for (auto pos = Properties::FIND_UNESCAPED(value, ref); pos != std::string::npos;
       pos = Properties::FIND_UNESCAPED(value, ref, pos + 1)) {
    auto const end = pos + ref.size();
    if (end == value.size() ||
        !(std::isalnum(static_cast<unsigned char>(value[end])) || value[end] == '_'))
      return true;
  }
  return false;
}

// which env: entries of a chain of files are used, the first file's first: per variable those up
//  to the first that replaces it; within a file the last entry for a variable is the first
inline std::vector<std::vector<bool>> ENV_USED(
    std::vector<std::vector<schema::EnvEntry>> const& chain) {
  std::vector<std::vector<bool>> used;
  std::unordered_set<std::string> replaced;
  for (auto const& entries : chain) {
    auto& u = used.emplace_back(entries.size(), true);
    for (std::size_t i = entries.size(); i-- > 0;) {
      auto const name = ENV_NAME(entries[i]);
      if (replaced.count(name))
        u[i] = false;
      else if (!ENV_EXTENDS(entries[i]))
        replaced.insert(name);
    }
  }
  return used;
}

template <typename HasProperties>
mkn::kul::env::Var PARSE_ENV_ENTRY(schema::EnvEntry const& entry,
                                   HasProperties const& hasProperties) {
  using namespace mkn::kul;
  if (auto const* line = std::get_if<std::string>(&entry)) {
    auto [name, value] = ENV_SPLIT(*line);
    // every unescaped $NAME (the whole name: not $NAME_X) and ${NAME}, the value set before
    auto replace = [](std::string const& n, std::string& in, std::string const& f,
                      bool const whole) {
      std::string const set = mkn::kul::env::GET(n.c_str());
      for (auto pos = Properties::FIND_UNESCAPED(in, f); pos != std::string::npos;
           pos = Properties::FIND_UNESCAPED(in, f, pos)) {
        if (auto const end = pos + f.size();
            whole && end < in.size() &&
            (std::isalnum(static_cast<unsigned char>(in[end])) || in[end] == '_')) {
          pos = end;
          continue;
        }
        in.replace(pos, f.size(), set);
        pos += set.size();
      }
    };
    replace(name, value, "$" + name, true);
    replace(name, value, "${" + name + "}", false);
    return env::Var(name, Properties::RESOLVE(hasProperties, value), env::Var::Mode::REPL);
  }

  auto const& env = std::get<schema::Env>(entry);
  env::Var::Mode mode = env::Var::Mode::PREP;
  if (env.mode == Constants::STR_APPEND)
    mode = env::Var::Mode::APPE;
  else if (env.mode == Constants::STR_REPLACE)
    mode = env::Var::Mode::REPL;
  return env::Var(env.name, Properties::RESOLVE(hasProperties, env.value), mode);
}

}  // namespace maiken

#endif /* MAIKEN_ENV_HPP */
