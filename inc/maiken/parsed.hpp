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

// a member's values, read as its declaration says: Parsed<Parser> holds the schema lines it was
//  given (each resolved in its origin, parsed and validated when added) and literals (from
//  modules, the command line, build directories) used as given

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace maiken {

class Application;
class Settings;

// the file whose properties resolve a value, named in its errors
using Origin = std::variant<Application const*, Settings const*>;

std::string resolve(Origin const& origin, std::string const& s);
std::string origin_file(Origin const& origin);

// store: the values kept, read many times or referenced (LinkDAO); generate: the lines read again
//  each time (not yet: with the first member that needs it)
enum class Keep : std::uint8_t { generate, store };

// Parser: words(line) the line's words, value(word resolved, origin) one value (or an exit naming
//  origin's file). Values are unique, the first kept
template <typename Parser, Keep keep = Keep::store>
class Parsed {
  static_assert(keep == Keep::store, "Keep::generate: not yet");

 public:
  using value_type = typename Parser::value_type;

  void add(std::string const& line, Origin const& origin);  // a schema line
  void push_back(value_type const& v);                      // literals
  void push_front(value_type const& v);                     // first, wherever it was
  void replace(value_type const& from, value_type const& to);

  bool contains(value_type const& v) const;
  std::size_t size() const { return values_.size(); }
  bool empty() const { return values_.empty(); }
  std::vector<value_type> const& values() const { return values_; }
  auto begin() const { return values_.begin(); }
  auto end() const { return values_.end(); }

 private:
  struct Line {
    std::string line;
    Origin origin;
  };
  std::vector<Line> lines_;  // what was read
  std::vector<value_type> values_;
};

// path: and the settings file's path:: Dir::PARSE_LIST, each an existing directory
struct LibraryPathParser {
  using value_type = std::string;
  static std::vector<std::string> words(std::string const& line);
  static value_type value(std::string const& word, Origin const& origin);
};

}  // namespace maiken

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::add(std::string const& line, Origin const& origin) {
  for (auto const& word : Parser::words(line))
    push_back(Parser::value(maiken::resolve(origin, word), origin));
  lines_.push_back(Line{line, origin});
}

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::push_back(value_type const& v) {
  if (!contains(v)) values_.push_back(v);
}

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::push_front(value_type const& v) {
  std::erase(values_, v);
  values_.insert(values_.begin(), v);
}

template <typename Parser, maiken::Keep keep>
void maiken::Parsed<Parser, keep>::replace(value_type const& from, value_type const& to) {
  if (from == to) return;
  auto const it = std::find(values_.begin(), values_.end(), from);
  if (it == values_.end()) return;
  if (contains(to))
    values_.erase(it);
  else
    *it = to;
}

template <typename Parser, maiken::Keep keep>
bool maiken::Parsed<Parser, keep>::contains(value_type const& v) const {
  return std::find(values_.begin(), values_.end(), v) != values_.end();
}

#endif  // MAIKEN_PARSED_HPP_
