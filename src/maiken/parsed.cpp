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
#include "maiken/parsed.hpp"

#include "maiken/app.hpp"
#include "maiken/project.hpp"
#include "maiken/property.hpp"
#include "maiken/settings.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/string.hpp"

#include <string>
#include <utility>
#include <vector>

namespace {
std::string file_of(maiken::Application const& app) { return app.project().file(); }
std::string file_of(maiken::Settings const& settings) { return settings.file(); }

std::string trimmed(std::string s) {
  mkn::kul::String::TRIM(s);
  return s;
}

// each path of the line, resolved in its file, an existing directory
std::vector<std::string> directories(std::string const& line, auto const& origin,
                                     std::string const& what) {
  std::vector<std::string> out;
  for (auto const& word : mkn::kul::Dir::PARSE_LIST(line)) {
    mkn::kul::Dir const d(maiken::Properties::RESOLVE(origin, word));
    if (!d) KEXIT(1, what, " does not exist\n", d.path(), "\n", file_of(origin));
    out.push_back(d.real());
  }
  return out;
}
}  // namespace

auto maiken::LibraryPathParser::parse(std::string const& line, Application const& app)
    -> std::vector<value_type> {
  return directories(line, app, "library path");
}

auto maiken::LibraryPathParser::parse(std::string const& line, Settings const& settings)
    -> std::vector<value_type> {
  return directories(line, settings, "library path");
}

auto maiken::LibraryParser::parse(std::string const& line, Application const& app)
    -> std::vector<value_type> {
  std::vector<value_type> out;
  for (auto const& word : mkn::kul::Dir::PARSE_LIST(line))
    for (auto& lib : mkn::kul::Dir::PARSE_LIST(Properties::RESOLVE(app, word)))
      out.push_back(std::move(lib));
  return out;
}

auto maiken::IncludeParser::parse(std::string const& line, Application const& app)
    -> std::vector<value_type> {
  std::vector<value_type> out;
  if (auto const comma = line.rfind(','); comma != std::string::npos) {
    auto const words = mkn::kul::Dir::PARSE_LIST(line.substr(0, comma));
    if (words.size() != 1) KEXIT(1, "include invalid format\n", line, "\n", file_of(app));
    auto const path = Properties::RESOLVE(app, words[0]);
    if (mkn::kul::File const f(path); f)
      KEXIT(1, "include file does not support CSV syntax\n\t", path, "\n", file_of(app));
    mkn::kul::Dir const d(path);
    if (!d) KEXIT(1, "include does not exist\n", d.path(), "\n", file_of(app));
    try {
      out.emplace_back(d.real(), mkn::kul::String::BOOL(trimmed(line.substr(comma + 1))));
    } catch (mkn::kul::StringException const&) {
      KEXIT(1, "include contains invalid bool value\n", line, "\n", file_of(app));
    }
    return out;
  }
  for (auto const& word : mkn::kul::Dir::PARSE_LIST(line)) {
    auto const path = Properties::RESOLVE(app, word);
    if (mkn::kul::Dir const d(path); d)
      out.emplace_back(d.real(), true);
    else if (mkn::kul::File const f(path); f)
      out.emplace_back(f.real(), false);
    else
      KEXIT(1, "include does not exist\n", path, "\n", file_of(app));
  }
  return out;
}

auto maiken::IncludeParser::parse(std::string const& line, Settings const& settings)
    -> std::vector<value_type> {
  std::vector<value_type> out;
  for (auto& d : directories(line, settings, "include")) out.emplace_back(std::move(d), false);
  return out;
}
