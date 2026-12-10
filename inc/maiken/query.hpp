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
#ifndef MAIKEN_QUERY_HPP
#define MAIKEN_QUERY_HPP

// maiken's steps for kul's yaml walks (mkn/kul/yaml/query.hpp): a value is resolved where it was
//  written, its origin the Application (a profile's node) or the Settings file it came from

#include "maiken/property.hpp"
#include "maiken/settings.hpp"
#include "mkn/kul/generator.hpp"
#include "mkn/kul/yaml/query.hpp"
#include "yaml-cpp/yaml.h"

#include <string>
#include <vector>

namespace maiken {

// a line of paths (path:, lib:, if_lib, settings inc: / path:): split on spaces and tabs. A space
//  stays in a path quoted ("..." or '...', literal inside) or escaped as "\ " outside quotes (the
//  form mkn writes Windows' INCLUDE / LIB in: C:\Program\ Files\...). Any other backslash is the
//  path's (C:\SDK\lib, \\server\share, "C:\Program Files\SDK\")
inline std::vector<std::string> split_paths(std::string const& line);

// each value split as split_paths, each piece keeping its origin
struct Paths {};

template <typename Origin>
mkn::kul::Generator<mkn::kul::yaml::Found<Origin, std::string>> operator|(
    mkn::kul::Generator<mkn::kul::yaml::Found<Origin, std::string>> found, Paths);

// each value's ${...} resolved against its origin (Properties::RESOLVE)
struct Resolve {};

template <typename Origin>
mkn::kul::Generator<mkn::kul::yaml::Found<Origin, std::string>> operator|(
    mkn::kul::Generator<mkn::kul::yaml::Found<Origin, std::string>> found, Resolve);

// the settings files' roots, this one's then each super:'s, each its own origin
mkn::kul::Generator<mkn::kul::yaml::Found<Settings const*>> settings_roots();

}  // namespace maiken

template <typename Origin>
auto maiken::operator|(mkn::kul::Generator<mkn::kul::yaml::Found<Origin, std::string>> found,
                       Resolve) -> mkn::kul::Generator<mkn::kul::yaml::Found<Origin, std::string>> {
  for (auto const& f : found)
    co_yield mkn::kul::yaml::Found<Origin, std::string>{Properties::RESOLVE(*f.origin, f.value),
                                                        f.origin};
}

inline auto maiken::split_paths(std::string const& line) -> std::vector<std::string> {
  std::vector<std::string> out;
  std::string cur;
  char quote = 0;
  for (std::size_t i = 0; i < line.size(); ++i) {
    char const c = line[i];
    if (!quote && c == '\\' && i + 1 < line.size() && line[i + 1] == ' ')
      cur += line[++i];
    else if (quote && c == quote)
      quote = 0;
    else if (!quote && (c == '"' || c == '\''))
      quote = c;
    else if (!quote && (c == ' ' || c == '\t')) {
      if (cur.size()) out.push_back(cur);
      cur.clear();
    } else
      cur += c;
  }
  if (cur.size()) out.push_back(cur);
  return out;
}

template <typename Origin>
auto maiken::operator|(mkn::kul::Generator<mkn::kul::yaml::Found<Origin, std::string>> found, Paths)
    -> mkn::kul::Generator<mkn::kul::yaml::Found<Origin, std::string>> {
  for (auto const& f : found)
    for (auto& s : split_paths(f.value))
      co_yield mkn::kul::yaml::Found<Origin, std::string>{std::move(s), f.origin};
}

inline auto maiken::settings_roots()
    -> mkn::kul::Generator<mkn::kul::yaml::Found<Settings const*>> {
  for (auto const* settings : Settings::INSTANCE().chain())
    co_yield mkn::kul::yaml::Found<Settings const*>{settings->root(), settings};
}

#endif  // MAIKEN_QUERY_HPP
