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
#ifndef MAIKEN_DEPS_HPP
#define MAIKEN_DEPS_HPP

// dependencies and modules as specs (schema.hpp), found or fetched: what an Application depends
//  on, apart from the Application; popDepOrMod makes Applications of the specs

#include "maiken/schema.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"

#include <optional>
#include <string>
#include <vector>

namespace maiken {
class Application;
}  // namespace maiken

namespace maiken::deps {

// a -w / with: / dep: line's spec; -w / with: ones (not dep:) define MKN_WITH_<NAME>
struct With {
  schema::Mod spec = {};
  std::optional<std::string> define = {};
};

// name[profiles],... (-d, -t, -w): each name[profile] it names, "+" for every dependency
void parse_dependency_string(std::string s, mkn::kul::hash::set::String& include);

// a -w / with: / dep: line (name(scm)[profiles]#version&local): its specs, resolved in app
std::vector<With> with_specs(Application const& app, std::string const& line, bool const dep);
// a -m / mod: line (also {phase{args}}): its specs, resolved in app
std::vector<schema::Mod> mod_specs(Application const& app, std::string const& line);

// where spec's project is: its local:, else the repository's <name>/<version>
mkn::kul::Dir directory(Application const& app, schema::Dep const& spec, bool const module);
// spec's project checked out into dir (its scm:, else its name), its mkn.<os>.sh run
void fetch(Application const& app, schema::Dep const& spec, mkn::kul::Dir const& dir,
           bool const module);
// fetch, where spec's directory does not exist
void fetch_if_missing(Application const& app, schema::Dep const& spec, bool const module);

}  // namespace maiken::deps

namespace maiken::deps::detail {

void include_dependency(std::string const& s, std::string const& p,
                        mkn::kul::hash::set::String& include);
With with_spec(Application const& app, std::string const& with, bool const dep);
std::optional<schema::Mod> mod_spec(Application const& app, std::string mod);
std::optional<std::string> cache_version(std::string const& name, std::string const& type);
void write_cache_version(std::string const& name, std::string const& version,
                         std::string const& type);

}  // namespace maiken::deps::detail

#endif  // MAIKEN_DEPS_HPP
