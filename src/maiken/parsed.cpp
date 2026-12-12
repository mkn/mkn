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
#include "maiken/regex.hpp"
#include "maiken/settings.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/string.hpp"

#include <algorithm>
#include <regex>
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

// the line's parts between commas outside quotes, at most max + 1: the last keeps the rest
std::vector<std::string> split_commas(std::string const& line, std::size_t const max) {
  std::vector<std::string> out(1);
  char quote = 0;
  for (char const c : line) {
    if (quote) {
      if (c == quote) quote = 0;
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (c == ',' && out.size() <= max) {
      out.emplace_back();
      continue;
    }
    out.back() += c;
  }
  for (auto& s : out) mkn::kul::String::TRIM(s);
  return out;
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

auto maiken::SourceParser::patterns(std::string const& line, Application const& app)
    -> std::vector<std::string> {
  std::vector<std::string> out;
  for (auto const& word : mkn::kul::String::WORDS(split_commas(line, 1)[0]))
    out.push_back(Properties::RESOLVE(app, word));
  return out;
}

auto maiken::SourceParser::parse(std::string const& line, Application const& app)
    -> std::vector<value_type> {
  auto const pats = patterns(line, app);
  bool const dirs = std::ranges::any_of(pats, [](auto const& p) { return mkn::kul::Dir(p).is(); });
  auto const parts = split_commas(line, dirs ? 2 : 1);
  bool recurse = true;
  if (dirs && parts.size() > 1) try {
      recurse = mkn::kul::String::BOOL(parts[1]);
    } catch (mkn::kul::StringException const&) {
      KEXIT(1, "source contains invalid bool value\n", line, "\n", file_of(app));
    }
  auto const args = parts.size() == (dirs ? 3u : 2u) ? Properties::RESOLVE(app, parts.back()) : "";

  std::vector<value_type> out;
  for (auto const& p : pats) {
    if (mkn::kul::Dir const d(p); d.is())
      out.emplace_back(Source(d.real(), args), recurse);
    else if (mkn::kul::File const f(p); f)
      out.emplace_back(Source(f.real(), args), false);
    else {
      auto const files = Regexer::RESOLVE(p);
      if (files.empty()) KEXIT(1, "source does not exist\n", p, "\n", file_of(app));
      for (auto const& file : files) out.emplace_back(Source(file, args), false);
    }
  }
  return out;
}

void maiken::SourceParser::merge(value_type& existing, value_type const& v) {
  if (!existing.first.args.empty())
    KEXCEPT(maiken::Exception, "Source file being added twice: ", v.first.in, " ",
            existing.first.args);
  auto const recurse = existing.second || v.second;
  if (!v.first.args.empty()) existing = v;
  existing.second = recurse;
}

auto maiken::SkipParser::parse(std::string const& line, Application const& app)
    -> std::vector<value_type> {
  std::vector<value_type> out;
  for (auto const& word : mkn::kul::String::WORDS(line)) {
    auto const r = Properties::RESOLVE(app, word);
    if (mkn::kul::Dir const d(r); d.is())
      out.push_back(Skip{d.real(), true});
    else if (mkn::kul::File const f(r); f)
      out.push_back(Skip{f.real(), true});
    else {
      try {
        std::regex const check(r);
      } catch (std::regex_error const& e) {
        KEXIT(1, "src: skip: not a path, nor a regex: ", r, " (", e.what(), ")\n", file_of(app));
      }
      out.push_back(Skip{r, false});
    }
  }
  return out;
}

auto maiken::TestParser::parse(std::string const& line, Application const& app)
    -> std::vector<value_type> {
  auto const built = [&](std::string const& file) {
    return app.files().count(file.substr(file.rfind('.') + 1)) > 0;
  };
  std::vector<value_type> out;
  for (auto const& word : mkn::kul::String::WORDS(line)) {
    auto const pattern = Properties::RESOLVE(app, word);
    mkn::kul::File const f(pattern);
    if (Regexer::IS_PATTERN(pattern)) {
      auto const files = Regexer::RESOLVE(pattern);
      for (auto const& file : files)
        if (built(file)) out.push_back(mkn::kul::File(file).real());
      if (!files.empty() || !f) continue;  // matching nothing is no error, unless a file's name
    }
    if (!f) KEXIT(1, "test does not exist\n", pattern, "\n", file_of(app));
    if (built(pattern)) out.push_back(f.real());
  }
  return out;
}
