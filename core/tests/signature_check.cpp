// SPDX-License-Identifier: MIT
// Checks signatureFromSchema against the signatures lang-core derives from Zod, for every
// component of a library dump (library/*.json). Bindable props are read from the reference.
#include <fstream>
#include <iostream>
#include <iterator>
#include <regex>

#include "openui/json.hpp"
#include "openui/prompt.hpp"

using namespace openui;

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    std::ifstream f(argv[1]);
    const std::string text((std::istreambuf_iterator<char>(f)), {});
    const Value lib = *json::parse(text);
    const Object& defs = lib.asObject().get("schema").asObject().get("$defs").asObject();
    const Object& comps = lib.asObject().get("spec").asObject().get("components").asObject();
    const std::regex bindRe(R"((\w+)\??: \$binding<)");
    int pass = 0, fail = 0;
    for (const auto& [name, c] : comps.entries()) {
        const std::string want = c.asObject().get("signature").asString();
        std::vector<std::string> bindable;
        for (auto it = std::sregex_iterator(want.begin(), want.end(), bindRe); it != std::sregex_iterator(); ++it)
            bindable.push_back((*it)[1].str());
        const std::string got = signatureFromSchema(name, defs.get(name), bindable);
        if (got == want) {
            ++pass;
        } else {
            ++fail;
            std::cout << "DIFF " << name << "\n  want " << want << "\n  got  " << got << "\n";
        }
    }
    std::cout << pass << "/" << (pass + fail) << " signatures match\n";
    return fail ? 1 : 0;
}
