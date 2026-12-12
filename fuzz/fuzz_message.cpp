// SPDX-License-Identifier: MIT
// Stored-message markers and Cloud bundles, streaming and not; a built message parses back.
#include "common.hpp"
#include "openui/message.hpp"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    const std::string text(reinterpret_cast<const char*>(data), size);
    for (bool streaming : {false, true}) {
        auto m = openui::parseMessage(text, streaming);
        auto b = openui::parseResponseBundle(text, streaming);
        (void)m;
        (void)b;
    }
    // Content without marker lines survives buildMessage → parseMessage.
    if (text.find("]]>") == std::string::npos && text.find('\r') == std::string::npos) {
        openui::BuildMessageInput in;
        in.content = text;
        in.end = true;
        const auto back = openui::parseMessage(openui::buildMessage(in), false);
        FUZZ_ASSERT(back.content == text);
        FUZZ_ASSERT(back.end);
    }
    return 0;
}
