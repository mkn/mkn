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
#ifndef MAIKEN_DEPENDENCIES_HPP
#define MAIKEN_DEPENDENCIES_HPP

// what each object was built from, to build only what changed: doc/mkn/man/behaviour.md

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace maiken {
class Application;

namespace dependencies {

// a file as it was: last write, size, content (FNV-1a 64)
struct Stamp {
  std::int64_t mtime = 0;
  std::uint64_t size = 0;
  std::uint64_t hash = 0;
};

struct Record {
  std::uint64_t command = 0;                         // the compile command's hash
  std::vector<std::pair<std::string, Stamp>> files;  // read by the compile, absolute
  std::vector<std::string> imports, provides;        // C++ named modules
};

std::uint64_t hash(std::string_view s);

// incremental builds: the settings property mkn.compile.incremental (default true)
bool enabled();

// an object's dependency file
std::string file_for(std::string const& object);

// a build not keeping records (incremental off, --nodes): the records go, as its objects may be
//  built differently from what they say
void clear(Application const& app);

// bin/<profile>/.mkn/deps: a record per object built
class Records {
 public:
  explicit Records(Application const& app);

  // up to date: its object exists, built by the same command from files unchanged (same write
  //  time and size, else the same content, whose new stamp is kept)
  bool fresh(std::string const& object, std::string const& command);

  void record(std::string const& object, std::string const& command,
              std::vector<std::string> const& files, std::vector<std::string> imports,
              std::vector<std::string> provides);
  void forget(std::string const& object);

  // records of objects not among current: forgotten, their objects and dependency files removed
  void prune(std::set<std::string> const& current);

  std::map<std::string, Record> const& all() const { return records; }

  void save() const;

 private:
  std::optional<Stamp> now(std::string const& file, bool with_hash);

  std::string path;
  std::string project;  // relative files are relative to it
  std::map<std::string, Record> records;
  std::unordered_map<std::string, std::optional<Stamp>> stamps;  // this build's
  bool changed = false;
};

}  // namespace dependencies
}  // namespace maiken

#endif /* MAIKEN_DEPENDENCIES_HPP */
