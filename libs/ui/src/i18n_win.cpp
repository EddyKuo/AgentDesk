#include <windows.h>

#include "i18n_os.hpp"

namespace agentdesk::ui::i18n_os {

std::vector<std::string> preferred_language_tags() {
    ULONG count = 0;
    ULONG size = 0;
    if (!::GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &size) || size == 0)
        return {};
    std::wstring buf(size, L'\0');
    if (!::GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buf.data(), &size))
        return {};
    // A list of NUL-terminated names that ends with an empty one; the names are ASCII.
    std::vector<std::string> tags;
    for (const wchar_t* p = buf.c_str(); *p != L'\0'; p += std::wcslen(p) + 1) {
        std::string tag;
        for (const wchar_t* c = p; *c != L'\0'; ++c)
            tag += static_cast<char>(*c);
        tags.push_back(std::move(tag));
    }
    return tags;
}

}  // namespace agentdesk::ui::i18n_os
