// SPDX-License-Identifier: MIT
// The whole renderer runtime (parse, evaluate, store, queries, errors) on a manual event loop,
// streamed in two halves, then complete; tools answer every call.
#include <fstream>

#include "common.hpp"
#include "openui/runtime.hpp"

namespace {
std::shared_ptr<const openui::RuntimeLibrary> library() {
    static const auto lib = [] {
        std::ifstream f(OPENUI_LIBRARY_JSON);
        const std::string text((std::istreambuf_iterator<char>(f)), {});
        return openui::RuntimeLibrary::fromJson(*openui::json::parse(text));
    }();
    return lib;
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string text(reinterpret_cast<const char*>(data), size);
    auto scheduler = std::make_shared<openui::ManualScheduler>();
    auto tools = std::make_shared<openui::FunctionToolProvider>();
    for (const char* name : {"get_data", "list_items", "create_item"})
        tools->addSync(name, [](const openui::Object& args) { return openui::makeObject(args); });
    openui::RendererOptions o;
    o.library = library();
    o.scheduler = scheduler;
    o.toolProvider = [tools]() -> std::shared_ptr<openui::ToolProvider> { return tools; };
    // Every render may evaluate up to the limits (D17), several renders per input: smaller ones
    // keep each input fast under the sanitizers, through the same code (the defaults are tested
    // in limits_test).
    o.limits.maxSteps = 20000;
    o.limits.maxWeight = 200000;
    openui::RendererRuntime rt(o);
    const std::string half = text.substr(0, text.size() / 2);
    rt.render(&half, true);
    rt.mount();
    rt.render(&text, true);
    rt.commit();
    rt.render(&text, false);
    rt.commit();
    scheduler->run(10000);
    rt.render(&text, false);
    rt.commit();
    rt.unmount();
    return 0;
}
