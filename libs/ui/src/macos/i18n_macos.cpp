#include <CoreFoundation/CoreFoundation.h>

#include "../i18n_os.hpp"

namespace agentdesk::ui::i18n_os {

std::vector<std::string> preferred_language_tags() {
    std::vector<std::string> tags;
    CFArrayRef langs = CFLocaleCopyPreferredLanguages();
    if (langs == nullptr)
        return tags;
    for (CFIndex i = 0; i < CFArrayGetCount(langs); ++i) {
        const auto s = static_cast<CFStringRef>(CFArrayGetValueAtIndex(langs, i));
        char buf[64];
        if (CFStringGetCString(s, buf, sizeof buf, kCFStringEncodingUTF8))
            tags.emplace_back(buf);
    }
    CFRelease(langs);
    return tags;
}

}  // namespace agentdesk::ui::i18n_os
