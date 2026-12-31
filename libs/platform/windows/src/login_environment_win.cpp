// login_environment on Windows: the variables of the person and of the system, as the registry has
// them now, the way Explorer gives them to a program it starts.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <windows.h>
// userenv.h needs windows.h first.
#include <userenv.h>

#include <array>
#include <cwchar>
#include <memory>
#include <stdexcept>
#include <string_view>

#include "agentdesk/platform/system.hpp"
#include "agentdesk/platform/text.hpp"
#include "agentdesk/platform/win/error.hpp"
#include "agentdesk/platform/win/unique_handle.hpp"

namespace agentdesk::platform {

namespace {

// Names differ only in case: one variable to Windows.
void set(std::map<std::string, std::string>& vars, const std::string& name, const std::string& value) {
    std::erase_if(vars, [&](const auto& v) { return ::_stricmp(v.first.c_str(), name.c_str()) == 0; });
    vars[name] = value;
}

void copy_ours(std::map<std::string, std::string>& vars, const std::string& name) {
    try {
        if (const auto value = env_var(name); value && !value->empty())
            set(vars, name, *value);
    } catch (const std::exception&) {
        // A value that is not valid text: the program does without it.
    }
}

// The block can still hold references to variables that were added after PATH was put together
// (%ProgramFiles%).
std::string expanded(const std::string& path, HANDLE token) {
    std::wstring out(32768, L'\0');
    if (!::ExpandEnvironmentStringsForUserW(token, to_wide(path).c_str(), out.data(),
                                            static_cast<DWORD>(out.size())))
        win::throw_last_error("ExpandEnvironmentStringsForUserW");
    out.resize(std::wcslen(out.c_str()));
    return to_utf8(out);
}

std::map<std::string, std::string> settings_of_the_person() {
    HANDLE raw = nullptr;
    if (!::OpenProcessToken(::GetCurrentProcess(), TOKEN_QUERY | TOKEN_DUPLICATE, &raw))
        win::throw_last_error("OpenProcessToken");
    const win::UniqueHandle token(raw);
    void* raw_block = nullptr;
    if (!::CreateEnvironmentBlock(&raw_block, token.get(), FALSE))
        win::throw_last_error("CreateEnvironmentBlock");
    const std::unique_ptr<void, decltype(&::DestroyEnvironmentBlock)> block(raw_block,
                                                                            &::DestroyEnvironmentBlock);
    std::map<std::string, std::string> vars;
    for (const auto* p = static_cast<const wchar_t*>(block.get()); *p != L'\0'; p += std::wcslen(p) + 1) {
        const std::wstring_view entry(p);
        const auto eq = entry.find(L'=');
        if (eq == std::wstring_view::npos || eq == 0)
            continue;
        try {
            set(vars, to_utf8(entry.substr(0, eq)), to_utf8(entry.substr(eq + 1)));
        } catch (const std::exception&) {
            // Not valid text: left out.
        }
    }
    for (auto& [name, value] : vars)
        if (::_stricmp(name.c_str(), "PATH") == 0 && value.find('%') != std::string::npos)
            value = expanded(value, token.get());
    return vars;
}

// What programs cannot do without, from our own environment.
constexpr std::array kBasics = {
    "SystemRoot",   "windir",      "ComSpec",           "PATHEXT",
    "SystemDrive",  "TEMP",        "TMP",               "PATH",
    "ProgramFiles", "ProgramData", "ProgramFiles(x86)", "ProgramW6432",
    "OS",           "PROCESSOR_ARCHITECTURE", "NUMBER_OF_PROCESSORS", "CommonProgramFiles",
    "CommonProgramFiles(x86)", "CommonProgramW6432"};

}  // namespace

LoginEnvironment login_environment(const std::filesystem::path& /*printer*/,
                                   const std::vector<std::string>& keep) {
    LoginEnvironment out;
    try {
        out.vars = settings_of_the_person();
    } catch (const std::exception& e) {
        out.error = e.what();
        out.vars.clear();
        for (const char* name : kBasics)
            copy_ours(out.vars, name);
    }
    // The folders of the account we run as: they decide where settings and data are.
    for (const char* name : {"USERPROFILE", "LOCALAPPDATA", "APPDATA", "USERNAME"})
        copy_ours(out.vars, name);
    for (const auto& name : keep)
        copy_ours(out.vars, name);
    return out;
}

}  // namespace agentdesk::platform
