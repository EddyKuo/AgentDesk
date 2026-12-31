// resume.hpp on Windows.
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <windows.h>
// sddl.h, userenv.h and winternl.h need windows.h first.
#include <algorithm>
#include <memory>
#include <optional>
#include <system_error>
#include <vector>

#include <sddl.h>
#include <userenv.h>
#include <winternl.h>

#include "agentdesk/platform/resume.hpp"
#include "agentdesk/platform/win/error.hpp"
#include "agentdesk/platform/win/process_tree.hpp"
#include "agentdesk/platform/win/unique_handle.hpp"

namespace agentdesk::platform {

using win::UniqueHandle;

namespace {

UniqueHandle token_of(HANDLE process) {
    HANDLE token = nullptr;
    return UniqueHandle(::OpenProcessToken(process, TOKEN_QUERY, &token) ? token : nullptr);
}

// The account a token stands for, as its SID; empty when it cannot be read.
std::string account_of(HANDLE token) {
    DWORD size = 0;
    ::GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    if (size < sizeof(TOKEN_USER))
        return {};
    std::vector<std::max_align_t> buffer(size / sizeof(std::max_align_t) + 1);
    if (!::GetTokenInformation(token, TokenUser, buffer.data(), size, &size))
        return {};
    LPWSTR text = nullptr;
    if (!::ConvertSidToStringSidW(reinterpret_cast<const TOKEN_USER*>(buffer.data())->User.Sid, &text))
        return {};
    const std::unique_ptr<wchar_t, decltype(&::LocalFree)> owned(text, &::LocalFree);
    return win::to_utf8(text);
}

using NtQueryInformationProcessFn = LONG(NTAPI*)(HANDLE, PROCESSINFOCLASS, PVOID, ULONG, PULONG);

// The pid that started `process`; nullopt when the system does not say.
std::optional<DWORD> parent_of(HANDLE process) {
    static const auto query = reinterpret_cast<NtQueryInformationProcessFn>(reinterpret_cast<void*>(
        ::GetProcAddress(::GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")));
    PROCESS_BASIC_INFORMATION info{};
    if (query == nullptr || query(process, ProcessBasicInformation, &info, sizeof(info), nullptr) != 0)
        return std::nullopt;
    // Reserved3 is InheritedFromUniqueProcessId.
    return static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(info.Reserved3));
}

std::uint64_t ticks(const FILETIME& t) {
    return (static_cast<std::uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
}

// The profile folder the system has for this account. USERPROFILE is not asked: anyone who starts us
// can set it.
std::filesystem::path account_profile() {
    const UniqueHandle token = token_of(::GetCurrentProcess());
    if (!token)
        win::throw_last_error("OpenProcessToken");
    DWORD size = 0;
    ::GetUserProfileDirectoryW(token.get(), nullptr, &size);
    std::wstring dir(size, L'\0');
    if (size == 0 || !::GetUserProfileDirectoryW(token.get(), dir.data(), &size))
        win::throw_last_error("GetUserProfileDirectoryW");
    dir.resize(dir.find(L'\0'));
    return dir;
}

}  // namespace

ProcessLook look_at_process(std::uint32_t pid) {
    ProcessLook out;
    const UniqueHandle process(::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    if (!process) {
        // Any other error (access denied) is about a process that is there.
        if (::GetLastError() == ERROR_INVALID_PARAMETER)
            out.presence = ProcessLook::Presence::kGone;
        return out;
    }
    FILETIME started{};
    FILETIME ended{};
    FILETIME kernel{};
    FILETIME user{};
    if (!::GetProcessTimes(process.get(), &started, &ended, &kernel, &user))
        return out;
    if (ticks(ended) != 0) {  // ended, but someone still holds a handle to it
        out.presence = ProcessLook::Presence::kGone;
        return out;
    }
    const auto parent = parent_of(process.get());
    const UniqueHandle token = token_of(process.get());
    if (!parent || !token)
        return out;
    out.account = account_of(token.get());
    if (out.account.empty())
        return out;
    out.presence = ProcessLook::Presence::kAlive;
    out.identity = {pid, ticks(started)};
    out.parent = *parent;
    return out;
}

std::string process_folder(std::uint32_t pid) {
    try {
        return win::to_utf8(win::process_cwd(pid));
    } catch (const std::exception&) {  // not valid UTF-16
        return {};
    }
}

std::string resume_account() {
    const UniqueHandle token = token_of(::GetCurrentProcess());
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    if (!token || !::GetTokenInformation(token.get(), TokenElevation, &elevation, sizeof(elevation), &size) ||
        elevation.TokenIsElevated != 0)
        return {};
    return account_of(token.get());
}

void create_private_folder(const std::filesystem::path& dir) {
    // Private by what it inherits from the profile folder; is_private_folder checks that it is there.
    if (!::CreateDirectoryW(dir.c_str(), nullptr) && ::GetLastError() != ERROR_ALREADY_EXISTS)
        win::throw_last_error("CreateDirectoryW");
}

bool is_private_folder(const std::filesystem::path& dir) {
    const DWORD attributes = ::GetFileAttributesW(dir.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0 ||
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
        return false;
    try {
        const auto profile = std::filesystem::canonical(account_profile());
        const auto real = std::filesystem::canonical(dir);
        const auto [p, r] = std::mismatch(profile.begin(), profile.end(), real.begin(), real.end());
        return p == profile.end() && r != real.end();
    } catch (const std::exception&) {
        return false;
    }
}

void write_private_file(const std::filesystem::path& file, std::string_view contents) {
    UniqueHandle out(::CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                   FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    if (!win::is_valid(out))
        win::throw_last_error("CreateFileW");
    DWORD written = 0;
    if (!::WriteFile(out.get(), contents.data(), static_cast<DWORD>(contents.size()), &written, nullptr) ||
        written != contents.size()) {
        const DWORD error = ::GetLastError();
        out.reset();
        ::DeleteFileW(file.c_str());
        throw std::system_error(static_cast<int>(error), std::system_category(), "WriteFile");
    }
}

bool is_private_file(const std::filesystem::path& file) {
    const DWORD attributes = ::GetFileAttributesW(file.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == 0;
}

bool rename_without_replacing(const std::filesystem::path& from, const std::filesystem::path& to) {
    return ::MoveFileExW(from.c_str(), to.c_str(), 0) != FALSE;
}

// GetSystemMetrics always knows; there is nothing to watch.
void watch_for_shutdown() {}

bool system_shutting_down() {
    return ::GetSystemMetrics(SM_SHUTTINGDOWN) != 0;
}

bool is_shutdown_signal(int /*signal*/) {
    return false;
}

}  // namespace agentdesk::platform
