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

inline auto maiken::settings_roots()
    -> mkn::kul::Generator<mkn::kul::yaml::Found<Settings const*>> {
  for (auto const* settings : Settings::INSTANCE().chain())
    co_yield mkn::kul::yaml::Found<Settings const*>{settings->root(), settings};
}

#endif  // MAIKEN_QUERY_HPP
