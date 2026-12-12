// SPDX-License-Identifier: MIT
// Streaming cost: how long one chunk takes to become a ParseResult (parser) and an evaluated tree
// (the whole renderer runtime), as programs grow. Prints a table, or JSON with --json.
//
//   openui-bench [--json] [--repeat N]
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "openui/json.hpp"
#include "openui/parser.hpp"
#include "openui/runtime.hpp"
#include "programs.hpp"

using namespace openui;
using Clock = std::chrono::steady_clock;

namespace {

struct Stats {
    double totalMs = 0, meanUs = 0, p50Us = 0, p99Us = 0, maxUs = 0;
    std::size_t chunks = 0;
};

Stats summarize(std::vector<double> us) {
    Stats s;
    s.chunks = us.size();
    if (us.empty()) return s;
    for (double u : us) s.totalMs += u / 1000;
    std::sort(us.begin(), us.end());
    s.meanUs = s.totalMs * 1000 / static_cast<double>(us.size());
    s.p50Us = us[us.size() / 2];
    s.p99Us = us[std::min(us.size() - 1, static_cast<std::size_t>(static_cast<double>(us.size()) * 0.99))];
    s.maxUs = us.back();
    return s;
}

/// ~4 characters per token, the way models stream.
std::vector<std::string> chunks(const std::string& text, std::size_t size) {
    std::vector<std::string> out;
    for (std::size_t i = 0; i < text.size(); i += size) out.push_back(text.substr(i, size));
    return out;
}

double us(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::micro>(b - a).count();
}

}  // namespace

int main(int argc, char** argv) {
    bool asJson = false;
    int repeat = 3;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--json"))
            asJson = true;
        else if (!std::strcmp(argv[i], "--repeat") && i + 1 < argc)
            repeat = std::atoi(argv[++i]);
    }
    std::ifstream f(std::string(OPENUI_SOURCE_DIR) + "/library/openui.json");
    const std::string libText((std::istreambuf_iterator<char>(f)), {});
    const Value libJson = *json::parse(libText);
    const auto lib = RuntimeLibrary::fromJson(libJson);

    Array rows;
    if (!asJson)
        std::printf("%-28s %6s %6s | %-34s | %-34s | %9s\n", "program", "bytes", "chunks",
                    "parser per chunk (mean/p99/max µs)", "runtime per chunk (mean/p99/max µs)", "batch µs");
    for (const auto& prog : benchPrograms()) {
        const auto parts = chunks(prog.text, 4);
        Stats parse, runtime;
        double batchUs = 1e18;
        for (int r = 0; r < repeat; ++r) {
            // Parser: StreamParser.push per chunk.
            std::vector<double> times;
            StreamParser sp(lib->compiled, lib->root);
            for (const auto& c : parts) {
                const auto t0 = Clock::now();
                sp.push(c);
                times.push_back(us(t0, Clock::now()));
            }
            const auto t0 = Clock::now();
            sp.result(true);
            times.back() += us(t0, Clock::now());
            Stats s = summarize(times);
            if (r == 0 || s.totalMs < parse.totalMs) parse = s;

            // Runtime: render + commit per chunk (parse, evaluate, state, queries, errors).
            auto scheduler = std::make_shared<ManualScheduler>();
            RendererOptions o;
            o.library = lib;
            o.scheduler = scheduler;
            RendererRuntime rt(o);
            std::string text;
            times.clear();
            bool mounted = false;
            for (std::size_t k = 0; k < parts.size(); ++k) {
                text += parts[k];
                const bool streaming = k + 1 < parts.size();
                const auto a = Clock::now();
                rt.render(&text, streaming);
                if (!mounted) {
                    rt.mount();
                    mounted = true;
                } else {
                    rt.commit();
                }
                rt.render(&text, streaming);
                times.push_back(us(a, Clock::now()));
            }
            s = summarize(times);
            if (r == 0 || s.totalMs < runtime.totalMs) runtime = s;

            Parser batch(lib->compiled, lib->root);
            const auto b0 = Clock::now();
            auto res = batch.parse(prog.text);
            batchUs = std::min(batchUs, us(b0, Clock::now()));
            (void)res;
        }
        if (asJson) {
            auto st = [](const Stats& s) {
                Object o;
                o.set("totalMs", s.totalMs);
                o.set("meanUs", s.meanUs);
                o.set("p50Us", s.p50Us);
                o.set("p99Us", s.p99Us);
                o.set("maxUs", s.maxUs);
                o.set("chunks", static_cast<double>(s.chunks));
                return makeObject(std::move(o));
            };
            Object row;
            row.set("program", prog.name);
            row.set("bytes", static_cast<double>(prog.text.size()));
            row.set("parser", st(parse));
            row.set("runtime", st(runtime));
            row.set("batchUs", batchUs);
            rows.push_back(makeObject(std::move(row)));
        } else {
            std::printf("%-28s %6zu %6zu | %8.1f %8.1f %8.1f %8s | %8.1f %8.1f %8.1f %8s | %9.1f\n", prog.name.c_str(),
                        prog.text.size(), parse.chunks, parse.meanUs, parse.p99Us, parse.maxUs, "", runtime.meanUs,
                        runtime.p99Us, runtime.maxUs, "", batchUs);
        }
    }
    if (asJson) std::printf("%s\n", json::stringify(makeArray(std::move(rows))).c_str());
    return 0;
}
