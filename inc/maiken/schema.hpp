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
#ifndef MAIKEN_SCHEMA_HPP
#define MAIKEN_SCHEMA_HPP

// A project file (mkn.yaml) as DAOs: their fields() are its schema, read and checked with
//  mkn::kul::dao::read (unknown keys, required ones, shapes). Values are as written: properties
//  (${...}) resolve later, where each was written.

#include "mkn/kul/dao.hpp"
#include "mkn/kul/dao/yaml.hpp"
#include "yaml-cpp/yaml.h"

#include <optional>
#include <string>
#include <tuple>
#include <variant>
#include <vector>

namespace maiken::schema {

namespace dao = mkn::kul::dao;

using text = std::optional<std::string>;
// lines of names (name(scm)[profiles]#version&local{bon}), or a list of maps
template <typename Map>
using list_of = std::variant<std::vector<Map>, std::vector<std::string>>;

struct Dep {
  text name = {}, version = {}, profile = {}, scm = {}, local = {};

  static auto fields(auto& self);
};

struct Mod : Dep {  // a dependency that is a module: its binary, its arguments per phase
  text bin = {};
  std::optional<YAML::Node> init = {}, compile = {}, link = {}, test = {}, pack = {};

  static auto fields(auto& self);
};

struct Env {
  std::string name = {}, value = {};
  text mode = {};  // append, prepend or replace

  static auto fields(auto& self);
};

// an env: entry: a map, or NAME=value; env: lines, or a list of entries
using EnvEntry = std::variant<Env, std::string>;
using EnvList = std::variant<std::vector<EnvEntry>, std::vector<std::string>>;

struct Src {  // src: as a map
  text paths = {}, files = {}, skip = {};

  static auto fields(auto& self);
};

// the keys a profile and the file's root share
struct Keys {
  text parent = {}, inc = {}, path = {}, lib = {}, link = {}, lang = {}, main = {}, test = {},
       bin = {}, mode = {}, arg = {}, install = {}, out = {}, self = {}, sub = {}, walk = {},
       with = {};
  std::optional<std::variant<Src, std::string>> src = {};
  std::optional<std::variant<dao::entries<std::string>, std::string>> pub_arg =
      {};  // a map: if_arg's
  std::optional<EnvList> env = {};
  std::optional<list_of<Dep>> dep = {};
  std::optional<list_of<Mod>> mod = {};
  dao::entries<list_of<Dep>> if_dep = {};  // keyed by OS
  dao::entries<list_of<Mod>> if_mod = {};
  dao::entries<std::string> if_arg = {}, if_inc = {}, if_lib = {}, if_src = {}, if_link = {};

  static auto fields(auto& self);
};

struct Profile : Keys {
  std::string name = {};

  static auto fields(auto& self);
};

struct Project : Keys {
  std::string name = {};
  text version = {}, scm = {}, super = {}, ext = {};
  dao::entries<std::string> property = {};
  std::vector<Profile> profile = {};

  static auto fields(auto& self);
};

// a settings file (settings.yaml)
struct Repos {
  text repo = {}, mod_repo = {};

  static auto fields(auto& self);
};

struct Local : Repos {
  text debugger = {};

  static auto fields(auto& self);
};

struct FileType {  // a file type's tools: type a list of extensions, e.g. cpp:cxx:cc
  std::string type = {}, compiler = {};
  text linker = {}, archiver = {};

  static auto fields(auto& self);
};

struct DistNode {
  std::string host = {}, port = {};
  text user = {}, pass = {};

  static auto fields(auto& self);
};

struct Dist {
  text port = {};
  std::vector<DistNode> nodes = {};

  static auto fields(auto& self);
};

struct CompilerMasks {
  dao::entries<std::string> mask = {};  // a compiler's key: names that are it, checked by Settings

  static auto fields(auto& self);
};

struct Settings {
  std::optional<std::variant<std::string, std::vector<std::string>>> super = {};
  dao::entries<std::string> property = {};
  text inc = {}, path = {};
  std::optional<Local> local = {};
  std::optional<Repos> remote = {};
  std::optional<EnvList> env = {};
  std::vector<FileType> file = {};
  std::optional<Dist> dist = {};
  std::optional<CompilerMasks> compiler = {};
  dao::entries<YAML::Node> find = {}, bin = {};

  static auto fields(auto& self);
};

}  // namespace maiken::schema

auto maiken::schema::Dep::fields(auto& self) {
  return std::tuple{dao::kv{"name", self.name}, dao::kv{"version", self.version},
                    dao::kv{"profile", self.profile}, dao::kv{"scm", self.scm},
                    dao::kv{"local", self.local}};
}

auto maiken::schema::Mod::fields(auto& self) {
  return std::tuple_cat(Dep::fields(self),
                        std::tuple{dao::kv{"bin", self.bin}, dao::kv{"init", self.init},
                                   dao::kv{"compile", self.compile}, dao::kv{"link", self.link},
                                   dao::kv{"test", self.test}, dao::kv{"pack", self.pack}});
}

auto maiken::schema::Env::fields(auto& self) {
  return std::tuple{dao::kv{"name", self.name, dao::required},
                    dao::kv{"value", self.value, dao::required}, dao::kv{"mode", self.mode}};
}

auto maiken::schema::Src::fields(auto& self) {
  return std::tuple{dao::kv{"paths", self.paths}, dao::kv{"files", self.files},
                    dao::kv{"skip", self.skip}};
}

auto maiken::schema::Keys::fields(auto& self) {
  return std::tuple{dao::kv{"parent", self.parent},   dao::kv{"inc", self.inc},
                    dao::kv{"src", self.src},         dao::kv{"path", self.path},
                    dao::kv{"lib", self.lib},         dao::kv{"link", self.link},
                    dao::kv{"lang", self.lang},       dao::kv{"main", self.main},
                    dao::kv{"test", self.test},       dao::kv{"bin", self.bin},
                    dao::kv{"mode", self.mode},       dao::kv{"arg", self.arg},
                    dao::kv{"pub_arg", self.pub_arg}, dao::kv{"install", self.install},
                    dao::kv{"out", self.out},         dao::kv{"self", self.self},
                    dao::kv{"sub", self.sub},         dao::kv{"walk", self.walk},
                    dao::kv{"with", self.with},       dao::kv{"env", self.env},
                    dao::kv{"dep", self.dep},         dao::kv{"if_dep", self.if_dep},
                    dao::kv{"mod", self.mod},         dao::kv{"if_mod", self.if_mod},
                    dao::kv{"if_arg", self.if_arg},   dao::kv{"if_inc", self.if_inc},
                    dao::kv{"if_lib", self.if_lib},   dao::kv{"if_src", self.if_src},
                    dao::kv{"if_link", self.if_link}};
}

auto maiken::schema::Profile::fields(auto& self) {
  return std::tuple_cat(std::tuple{dao::kv{"name", self.name, dao::required}}, Keys::fields(self));
}

auto maiken::schema::Project::fields(auto& self) {
  return std::tuple_cat(std::tuple{dao::kv{"name", self.name}, dao::kv{"version", self.version},
                                   dao::kv{"scm", self.scm}, dao::kv{"property", self.property},
                                   dao::kv{"super", self.super}, dao::kv{"ext", self.ext}},
                        Keys::fields(self), std::tuple{dao::kv{"profile", self.profile}});
}

auto maiken::schema::Repos::fields(auto& self) {
  return std::tuple{dao::kv{"repo", self.repo}, dao::kv{"mod-repo", self.mod_repo}};
}

auto maiken::schema::Local::fields(auto& self) {
  return std::tuple_cat(Repos::fields(self), std::tuple{dao::kv{"debugger", self.debugger}});
}

auto maiken::schema::FileType::fields(auto& self) {
  return std::tuple{dao::kv{"type", self.type, dao::required},
                    dao::kv{"compiler", self.compiler, dao::required},
                    dao::kv{"linker", self.linker}, dao::kv{"archiver", self.archiver}};
}

auto maiken::schema::DistNode::fields(auto& self) {
  return std::tuple{dao::kv{"host", self.host, dao::required},
                    dao::kv{"port", self.port, dao::required}, dao::kv{"user", self.user},
                    dao::kv{"pass", self.pass}};
}

auto maiken::schema::Dist::fields(auto& self) {
  return std::tuple{dao::kv{"port", self.port}, dao::kv{"nodes", self.nodes}};
}

auto maiken::schema::CompilerMasks::fields(auto& self) {
  return std::tuple{dao::kv{"mask", self.mask}};
}

// dist: only where mkn is built with it (mkn.ram and cereal)
auto maiken::schema::Settings::fields(auto& self) {
  return std::tuple_cat(
      std::tuple{dao::kv{"super", self.super}, dao::kv{"property", self.property},
                 dao::kv{"inc", self.inc}, dao::kv{"path", self.path}, dao::kv{"local", self.local},
                 dao::kv{"remote", self.remote}, dao::kv{"env", self.env},
                 dao::kv{"file", self.file}, dao::kv{"compiler", self.compiler},
                 dao::kv{"find", self.find}, dao::kv{"bin", self.bin}},
#if defined(MKN_WITH_MKN_RAM) && defined(MKN_WITH_IO_CEREAL)
      std::tuple {
        dao::kv { "dist", self.dist }
      }
#else
      std::tuple{}
#endif
  );
}

#endif  // MAIKEN_SCHEMA_HPP
