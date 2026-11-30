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
#ifndef MAIKEN_MODULES_HPP
#define MAIKEN_MODULES_HPP

// C++20 named modules: a profile's units in the order their imports need: doc/mkn/man/modules.md

#include "maiken/compiler.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace maiken {
class Application;

namespace modules {

// a module interface unit by its file type (cppm, ccm, cxxm, c++m)
bool is_interface(std::string const& file);

// units compiled one wave after the other, the units of a wave at once: one wave of the units
//  as given when nothing provides or imports a module, else the profile's own module units
//  scanned and waved by import, every unit finding the profile's and its dependencies' built
//  module interfaces (bin/<profile>/pcm)
// what a scanned unit provides and imports
struct Uses {
  std::vector<std::string> provides, imports;
};

std::vector<std::vector<CompilationUnit>> waves(Application const& app,
                                                std::vector<CompilationUnit> const& units,
                                                std::map<std::string, Uses>* uses = nullptr);

// app builds or imports named modules: an interface among sources, or built interfaces of its own
//  or of a dependency
bool used(Application const& app, std::vector<std::string> const& sources);

// the built interface of a module, of app or of a dependency, if any
std::optional<std::string> built_interface(Application const& app, Compiler const& comp,
                                           std::string const& logical);

}  // namespace modules
}  // namespace maiken

#endif /* MAIKEN_MODULES_HPP */
