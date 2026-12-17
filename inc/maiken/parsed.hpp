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
#ifndef MAIKEN_PARSED_HPP_
#define MAIKEN_PARSED_HPP_

// a member's values, read as its declaration says: Parsed<Parser> takes schema lines (parsed and
//  validated by Parser when added, errors naming the line's file) and literals (from modules, the
//  command line, build directories) used as given

#include "maiken/source.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace maiken {

class Application;
class Settings;

// store: the values kept, read many times or referenced (LinkDAO); generate: the lines read again
//  each time (not yet: with the first member that needs it)
enum class Keep : std::uint8_t { generate, store };

// Parser: parse(line, Application const& or Settings const&) the line's values (no overload: a
//  file that can't have the line); key(value) what makes values the same; unique: a value
//  already there is not added again, or, with merge(existing, value), merged into it
template <typename Parser, Keep keep = Keep::store>
class Parsed {
  static_assert(keep == Keep::store, "Keep::generate: not yet");

 public:
  using value_type = typename Parser::value_type;

  void add(std::string const& line, auto const* origin);       // a schema line, from its file
  void push_back(value_type const& v);                         // literals
  void push_front(value_type const& v);                        // first, wherever it was
  void move_back(value_type const& v);                         // last, wherever it was
  void replace(value_type const& from, value_type const& to);  // in from's place
  void clear() { values_.clear(); }

  bool contains(value_type const& v) const { return find(v) != values_.end(); }
  std::size_t size() const { return values_.size(); }
  bool empty() const { return values_.empty(); }
  std::vector<value_type> const& values() const { return values_; }
  auto begin() const { return values_.begin(); }
  auto end() const { return values_.end(); }

 private:
  static void merge(value_type&, value_type const&) {}  // the first kept
  static void merge(value_type& existing, value_type const& v)
    requires requires { Parser::merge(existing, v); }
  {
    Parser::merge(existing, v);
  }

  auto find(value_type const& v) const;
  void erase_first(value_type const& v);

  std::vector<value_type> values_;
};

// Dir::PARSE_LIST: split on spaces and tabs; a space stays in a path quoted ("..." or '...') or
//  as "\ " (mkn writes Windows' INCLUDE / LIB so); other backslashes are the path's (C:\SDK\lib)

// path:, settings path:: Dir::PARSE_LIST, each an existing directory
struct LibraryPathParser {
  using value_type = std::string;
  static constexpr bool unique = true;
  static std::vector<value_type> parse(std::string const& line, Application const& app);
  static std::vector<value_type> parse(std::string const& line, Settings const& settings);
  static std::string const& key(value_type const& v) { return v; }
};

// lib: names, a property can give several; repeats kept (static link orders)
struct LibraryParser {
  using value_type = std::string;
  static constexpr bool unique = false;
  static std::vector<value_type> parse(std::string const& line, Application const& app);
  static std::string const& key(value_type const& v) { return v; }
};

// inc:: Dir::PARSE_LIST, a directory public, a file private; or "directory, bool(public)".
//  settings inc:: directories, private
struct IncludeParser {
  using value_type = std::pair<std::string, bool>;  // path, public
  static constexpr bool unique = true;
  static std::vector<value_type> parse(std::string const& line, Application const& app);
  static std::vector<value_type> parse(std::string const& line, Settings const& settings);
  static std::string const& key(value_type const& v) { return v.first; }
  // public if either is: a dependency's public include reaches dependents
  static void merge(value_type& existing, value_type const& v) { existing.second |= v.second; }
};

// src: / if_src / -A: "<patterns>, [recurse], [args]": patterns (String::WORDS) of files,
//  directories or regexes (Regexer), recurse only when one is a directory; the rest, commas
//  and all, compile arguments for each file
struct SourceParser {
  using value_type = std::pair<Source, bool>;  // source, recurse (a directory)
  static constexpr bool unique = true;
  static std::vector<value_type> parse(std::string const& line, Application const& app);
  static std::string const& key(value_type const& v) { return v.first.in; }
  static void merge(value_type& existing, value_type const& v);  // args once, recursive if either
  static std::vector<std::string> patterns(std::string const& line, Application const& app);
};

// test:: String::WORDS, each a file or a regex (Regexer) of them: those of a type built (a
//  compiler in the settings file), each a test's source; a file named (not a regex) and missing
//  an error, whatever its type
struct TestParser {
  using value_type = std::string;
  static constexpr bool unique = true;
  static std::vector<value_type> parse(std::string const& line, Application const& app);
  static std::string const& key(value_type const& v) { return v; }
};

// src: skip:: String::WORDS, each an existing path (a directory: what is under it) or a regex
struct Skip {
  std::string entry;
  bool path;
};

struct SkipParser {
  using value_type = Skip;
  static constexpr bool unique = true;
  static std::vector<value_type> parse(std::string const& line, Application const& app);
  static std::string const& key(value_type const& v) { return v.entry; }
};

}  // namespace maiken

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::add(std::string const& line, auto const* origin) {
  for (auto const& v : Parser::parse(line, *origin)) push_back(v);
}

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::push_back(value_type const& v) {
  if (!Parser::unique) return values_.push_back(v);
  auto const it = std::find_if(values_.begin(), values_.end(),
                               [&](auto const& e) { return Parser::key(e) == Parser::key(v); });
  if (it == values_.end())
    values_.push_back(v);
  else
    merge(*it, v);
}

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::push_front(value_type const& v) {
  erase_first(v);
  values_.insert(values_.begin(), v);
}

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::move_back(value_type const& v) {
  erase_first(v);
  values_.push_back(v);
}

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::replace(value_type const& from, value_type const& to) {
  if (Parser::key(from) == Parser::key(to)) return;
  auto const it = find(from);
  if (it == values_.end()) return;
  auto const at = static_cast<std::size_t>(it - values_.begin());
  values_[at] = to;  // to where from was searched
  if (Parser::unique)
    for (std::size_t i = 0; i < values_.size(); ++i)
      if (i != at && Parser::key(values_[i]) == Parser::key(to)) {
        values_.erase(values_.begin() + static_cast<std::ptrdiff_t>(i));
        break;
      }
}

template <typename Parser, maiken::Keep keep>
auto maiken::Parsed<Parser, keep>::find(value_type const& v) const {
  return std::find_if(values_.begin(), values_.end(),
                      [&](auto const& e) { return Parser::key(e) == Parser::key(v); });
}

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::erase_first(value_type const& v) {
  if (auto const it = find(v); it != values_.end()) values_.erase(it);
}

#endif  // MAIKEN_PARSED_HPP_
