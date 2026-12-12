// SPDX-License-Identifier: MIT
// openui-prompt: print the system prompt for a component library.
//
//   openui-prompt --library FILE [--no-options | --options JSON] [--raw-spec JSON]
//   openui-prompt --cloud [--library FILE] [--options JSON] [--instructions TEXT]
//
// FILE is a library dump (`library/openui.json`: { spec, promptOptions }). By default the
// library's own prompt options are used; --options replaces them, --no-options drops them.
// --raw-spec renders a PromptSpec given directly (generatePrompt) and ignores --library.
// --cloud prints OpenUI Cloud's `]]>openui:config` block instead (generateSystemPrompt with
// cloud: true); without --library, Cloud's built-in chat library is used.

#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "openui/json.hpp"
#include "openui/prompt.hpp"

int main(int argc, char** argv) {
    std::string libraryPath, optionsJson, rawSpec, instructions;
    bool noOptions = false, optionsGiven = false, cloud = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--library" && i + 1 < argc)
            libraryPath = argv[++i];
        else if (a == "--options" && i + 1 < argc) {
            optionsJson = argv[++i];
            optionsGiven = true;
        } else if (a == "--raw-spec" && i + 1 < argc)
            rawSpec = argv[++i];
        else if (a == "--no-options")
            noOptions = true;
        else if (a == "--cloud")
            cloud = true;
        else if (a == "--instructions" && i + 1 < argc)
            instructions = argv[++i];
        else {
            std::fputs(
                "usage: openui-prompt --library FILE [--no-options | --options JSON] [--raw-spec JSON]\n"
                "       openui-prompt --cloud [--library FILE] [--options JSON] [--instructions TEXT]\n",
                stderr);
            return 2;
        }
    }
    std::string err;
    if (!rawSpec.empty()) {
        auto spec = openui::json::parse(rawSpec, &err);
        if (!spec) {
            std::fprintf(stderr, "openui-prompt: --raw-spec: %s\n", err.c_str());
            return 2;
        }
        std::cout << openui::generatePrompt(*spec);
        return 0;
    }
    if (cloud) {
        openui::Value library, options;
        if (!libraryPath.empty()) {
            std::ifstream lf(libraryPath, std::ios::binary);
            const std::string lt{std::istreambuf_iterator<char>(lf), std::istreambuf_iterator<char>()};
            auto l = openui::json::parse(lt, &err);
            if (!l || !l->isObject()) {
                std::fprintf(stderr, "openui-prompt: %s: %s\n", libraryPath.c_str(), err.c_str());
                return 2;
            }
            library = l->asObject().get("spec");
        }
        if (optionsGiven) {
            auto o = openui::json::parse(optionsJson, &err);
            if (!o) {
                std::fprintf(stderr, "openui-prompt: --options: %s\n", err.c_str());
                return 2;
            }
            options = *o;
        }
        try {
            std::cout << openui::generateCloudConfig(library, options, instructions);
        } catch (const std::exception& e) {
            std::cout << "throws: " << e.what();
        }
        return 0;
    }
    std::ifstream f(libraryPath, std::ios::binary);
    if (!f) {
        std::fprintf(stderr, "openui-prompt: cannot read %s\n", libraryPath.c_str());
        return 2;
    }
    const std::string text{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    auto lib = openui::json::parse(text, &err);
    if (!lib || !lib->isObject()) {
        std::fprintf(stderr, "openui-prompt: %s: %s\n", libraryPath.c_str(), err.c_str());
        return 2;
    }
    openui::Value options = noOptions ? openui::Value() : lib->asObject().get("promptOptions");
    if (optionsGiven) {
        auto o = openui::json::parse(optionsJson, &err);
        if (!o) {
            std::fprintf(stderr, "openui-prompt: --options: %s\n", err.c_str());
            return 2;
        }
        options = *o;
    }
    std::cout << openui::generateSystemPrompt(lib->asObject().get("spec"), options);
    return 0;
}
