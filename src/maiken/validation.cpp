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
// #include "mkn/kul/log.hpp"

#include "maiken/compiler/compilers.hpp"
#include "maiken/app.hpp"
#include "maiken/defs.hpp"
#include "maiken/project.hpp"
#include "maiken/property.hpp"
#include "mkn/kul/except.hpp"
#include "mkn/kul/lang/cpp/compilers.hpp"
#include "mkn/kul/map.hpp"
#include "mkn/kul/os.hpp"
#include "mkn/kul/string.hpp"
#include "yaml-cpp/yaml.h"

#include <algorithm>
#include <initializer_list>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class Validator : public maiken::Constants {
 private:
  std::vector<std::string> ifArgsLefts{"bin", "lib", "shared", "static"};
  std::vector<std::string> ifOSLefts{"bsd", "nix", "win"};
  Validator() {
    std::vector<std::string> ifLefts;
    for (auto const& s : maiken::Compilers::INSTANCE().keys()) ifArgsLefts.push_back(s);
    for (auto const& s : ifOSLefts)
      for (auto const& a : ifArgsLefts) ifLefts.push_back(s + "_" + a);
    for (auto const& s : ifLefts) ifArgsLefts.push_back(s);
    for (auto const& s : ifOSLefts) ifArgsLefts.push_back(s);
  }
  static Validator& INSTANCE() {
    static Validator v;
    return v;
  }
  // a map's keys among lefts (duplicates: refused when the file is read)
  template <typename T>
  static void IF_VALUEDATER(maiken::Application const& a, mkn::kul::dao::entries<T> const& entries,
                            std::string const& s, std::vector<std::string> const& lefts) {
    for (auto const& [key, value] : entries)
      if (std::find(lefts.begin(), lefts.end(), key) == lefts.end())
        KEXIT(1, "malformed " + s + " key, \n" + a.project().dir().path());
  }

 public:
  static void PRE_BUILD(maiken::Application const& a, maiken::schema::Keys const& k)
      KTHROW(maiken::Exception) {
    if (k.mode && *k.mode != STR_NONE && *k.mode != STR_STATIC && *k.mode != STR_SHARED)
      KEXIT(1, "mode tag invalid value, expects none/static/shared\n" + a.project().dir().path());
    auto const& args = INSTANCE().ifArgsLefts;
    auto const& oses = INSTANCE().ifOSLefts;
    IF_VALUEDATER(a, k.if_arg, STR_IF_ARG, args);
    IF_VALUEDATER(a, k.if_link, STR_IF_LNK, args);
    if (k.pub_arg && k.pub_arg->index() == 0)  // a map: keyed as if_arg
      IF_VALUEDATER(a, std::get<0>(*k.pub_arg), STR_PUB_ARG, args);
    IF_VALUEDATER(a, k.if_inc, STR_IF_INC, oses);
    IF_VALUEDATER(a, k.if_src, STR_IF_SRC, oses);
    IF_VALUEDATER(a, k.if_lib, STR_IF_LIB, oses);
    IF_VALUEDATER(a, k.if_dep, STR_IF_DEP, oses);
    IF_VALUEDATER(a, k.if_mod, STR_IF_MOD, oses);
    if (k.dep && k.dep->index() == 0)
      for (auto const& d : std::get<0>(*k.dep))
        if (!d.local && !d.name)
          KEXIT(1, "dependency name must exist if local tag does not\n" + a.project().dir().path());
  }
  static void POST_BUILD(maiken::Application const& a, maiken::schema::Keys const& k)
      KTHROW(maiken::Exception) {
    std::stringstream ss;
    for (auto const& f : a.files()) ss << f.first << " ";
    if (k.main && !a.files().count(k.main->substr(k.main->rfind(".") + 1)))
      KEXIT(1, "main tag invalid type, valid types are\n" + ss.str() + "\n" +
                   a.project().dir().path());
    else if (k.lang && !a.files().count(*k.lang))
      KEXIT(1, "lang tag invalid type, valid types are\n" + ss.str() + "\n" +
                   a.project().dir().path());
  }
  // whether pa is among pr's parents
  static bool PARENT_CYCLE(maiken::Application const& a, std::string const& pr,
                           std::string const& pa) {
    for (auto const& p1 : a.project().schema().profile) {
      if (p1.name != pr) continue;
      if (p1.parent) {
        std::string const resolved(maiken::Properties::RESOLVE(a, *p1.parent));
        return resolved == pa || PARENT_CYCLE(a, resolved, pa);
      }
    }
    return false;
  }
  static void SELF_CHECK(maiken::Application const& a, maiken::schema::Keys const& k,
                         std::vector<std::string> const& profiles) {
    if (k.self)
      for (auto const& s : mkn::kul::String::SPLIT(maiken::Properties::RESOLVE(a, *k.self), ' '))
        if (std::find(profiles.begin(), profiles.end(), s) == profiles.end())
          KEXIT(1, "Self tag references unknown profile: \"" + s + "\" in " +
                       a.project().dir().path());
  }
};

void maiken::Application::preSetupValidation() KTHROW(maiken::Exception) {
  auto const& file = project().schema();
  Validator::PRE_BUILD(*this, file);
  if (file.name.empty()) KEXIT(1, "Project name may not be empty\n" + project().dir().path());
  std::vector<std::string> profiles;
  for (auto const& profile : file.profile) {
    auto const& p = profile.name;
    if (p.empty()) KEXIT(1, "Profile name may not be empty\n" + project().dir().path());
    if (p.find("[") != std::string::npos || p.find("]") != std::string::npos)
      KEXIT(1, "Profile may not contain character \"[\" or \"]\"");
    if (p == file.name) KEXIT(1, "Profile may not have same name as project");
    if (p == "@")  // -p @, dep[@] and prebuilt keys' profile=@ mean the file's top level
      KEXIT(1, "Profile may not be named \"@\", it is the top level of " + project().file());
    if (std::find(profiles.begin(), profiles.end(), p) != profiles.end())
      KEXIT(1, "Duplicate profile name found");
    profiles.push_back(p);
    if (profile.parent) {
      std::string const resolved(Properties::RESOLVE(*this, *profile.parent));
      if (resolved == p) KEXIT(1, "Profile may not be its own parent");
      auto const parent = std::find_if(file.profile.begin(), file.profile.end(),
                                       [&](auto const& p1) { return p1.name == resolved; });
      if (parent == file.profile.end())
        KEXIT(1, "parent profile not found: " + resolved + "\n" + project().dir().path());
      if (Validator::PARENT_CYCLE(*this, parent->name, p))
        KEXIT(1, "Profile inheritence cycle detected");
    }
    Validator::PRE_BUILD(*this, profile);
  }
  if (file.parent && std::find(profiles.begin(), profiles.end(),
                               Properties::RESOLVE(*this, *file.parent)) == profiles.end())
    KEXIT(1, "Parent for default profile does not exist: \n" + project().dir().path());
  Validator::SELF_CHECK(*this, file, profiles);
  for (auto const& profile : file.profile) Validator::SELF_CHECK(*this, profile, profiles);
}

void maiken::Application::postSetupValidation() KTHROW(maiken::Exception) {
  Validator::POST_BUILD(*this, project().schema());
  for (auto const& profile : project().schema().profile) Validator::POST_BUILD(*this, profile);
}
