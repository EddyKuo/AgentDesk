// resume.hpp on macOS (ADR-30).
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include <array>
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <ctime>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include <arpa/inet.h>
#include <fcntl.h>
#include <libproc.h>
#include <notify.h>
#include <sys/proc.h>
#include <sys/proc_info.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include "agentdesk/platform/resume.hpp"
#include "posix_util.hpp"
#include "proc_info.hpp"

namespace agentdesk::platform {

namespace {

// What loginwindow says on the way to a restart or a shutdown. It ends programs well before
// agent-host is asked to stop, so waiting for our own SIGTERM would be too late. Only an announced
// restart or shutdown that has passed the point of no return counts: a plain sign-out does not, and
// neither does one the person cancelled.
class ShutdownWatch {
public:
    static ShutdownWatch& instance() {
        static auto* watch = new ShutdownWatch;  // never destroyed: its thread runs until we exit
        return *watch;
    }

    void start() {
        std::call_once(started_, [this] { listen(); });
    }

    bool in_progress() {
        const std::lock_guard lock(mutex_);
        return going_down_ && now_seconds() - *going_down_ <= kGoingDownFor;
    }

private:
    enum class Event { kAnnounced, kCancelled, kNoReturn };
    // An announcement nothing came of, and a shutdown that did not finish, are forgotten.
    static constexpr std::int64_t kAnnouncedFor = 2 * 60 * 60;
    static constexpr std::int64_t kGoingDownFor = 5 * 60;

    // Includes time asleep, unlike the clocks std::chrono offers.
    static std::int64_t now_seconds() {
        timespec t{};
        ::clock_gettime(CLOCK_MONOTONIC, &t);
        return t.tv_sec;
    }

    // Every name shares one descriptor, so the events arrive in the order they were posted.
    void listen() {
        static constexpr std::array<std::pair<const char*, Event>, 6> kNames = {{
            {"com.apple.system.loginwindow.restartinitiated", Event::kAnnounced},
            {"com.apple.system.loginwindow.shutdownInitiated", Event::kAnnounced},
            {"com.apple.system.loginwindow.likelyShutdown", Event::kAnnounced},
            {"com.apple.system.loginwindow.logoutcancelled", Event::kCancelled},
            {"com.apple.system.loginwindow.logoutNoReturn", Event::kNoReturn},
            {"com.apple.system.loginwindow.shutdownNoReturn", Event::kNoReturn},
        }};
        int fd = -1;
        std::map<int, Event> events;
        for (const auto& [name, event] : kNames) {
            int token = 0;
            if (::notify_register_file_descriptor(name, &fd, fd < 0 ? 0 : NOTIFY_REUSE, &token) !=
                NOTIFY_STATUS_OK)
                continue;
            events[token] = event;
        }
        if (fd < 0)
            return;  // programs ended by a shutdown then count as having ended
        std::thread([this, fd, events] {
            for (;;) {
                int token = 0;
                const ssize_t n = ::read(fd, &token, sizeof(token));
                if (n < 0 && errno == EINTR)
                    continue;
                if (n != static_cast<ssize_t>(sizeof(token)))
                    return;
                if (const auto it = events.find(static_cast<int>(ntohl(static_cast<std::uint32_t>(token))));
                    it != events.end())
                    handle(it->second);
            }
        }).detach();
    }

    void handle(Event event) {
        const std::lock_guard lock(mutex_);
        const auto now = now_seconds();
        switch (event) {
            case Event::kAnnounced:
                announced_ = now;
                break;
            case Event::kCancelled:
                announced_.reset();
                break;
            case Event::kNoReturn:
                if (announced_ && now - *announced_ <= kAnnouncedFor)
                    going_down_ = now;
                announced_.reset();
                break;
        }
    }

    std::once_flag started_;
    std::mutex mutex_;
    std::optional<std::int64_t> announced_;
    std::optional<std::int64_t> going_down_;
};

bool ours_alone(const struct stat& st) {
    return st.st_uid == ::geteuid() && (st.st_mode & 0077) == 0;
}

}  // namespace

ProcessLook look_at_process(std::uint32_t pid) {
    ProcessLook out;
    const auto raw = static_cast<pid_t>(pid);
    if (raw <= 0)
        return out;
    proc_bsdinfo info{};
    errno = 0;
    if (::proc_pidinfo(raw, PROC_PIDTBSDINFO, 0, &info, sizeof(info)) != static_cast<int>(sizeof(info))) {
        if (errno == ESRCH)
            out.presence = ProcessLook::Presence::kGone;
        return out;
    }
    if (info.pbi_status == SZOMB) {
        out.presence = ProcessLook::Presence::kGone;
        return out;
    }
    // The start on the clock that is never set back: a parent's is never later than its child's.
    rusage_info_v0 usage{};
    if (::proc_pid_rusage(raw, RUSAGE_INFO_V0, reinterpret_cast<rusage_info_t*>(&usage)) != 0)
        return out;
    out.presence = ProcessLook::Presence::kAlive;
    out.identity = {pid, usage.ri_proc_start_abstime};
    out.parent = info.pbi_ppid;
    out.account = std::to_string(info.pbi_uid);
    return out;
}

std::string process_folder(std::uint32_t pid) {
    return posix::describe_process(static_cast<pid_t>(pid)).cwd;
}

std::string resume_account() {
    const uid_t uid = ::geteuid();
    return uid != 0 && uid == ::getuid() ? std::to_string(uid) : std::string();
}

void create_private_folder(const std::filesystem::path& dir) {
    if (::mkdir(dir.c_str(), 0700) != 0 && errno != EEXIST)
        posix::throw_errno("mkdir");
}

bool is_private_folder(const std::filesystem::path& dir) {
    struct stat st{};
    return ::lstat(dir.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && ours_alone(st);
}

void write_private_file(const std::filesystem::path& file, std::string_view contents) {
    posix::UniqueFd fd(::open(file.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600));
    if (!fd.valid())
        posix::throw_errno("open");
    while (!contents.empty()) {
        const ssize_t n = ::write(fd.get(), contents.data(), contents.size());
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            const int error = errno;
            ::unlink(file.c_str());
            throw std::system_error(error, std::generic_category(), "write");
        }
        contents.remove_prefix(static_cast<std::size_t>(n));
    }
}

bool is_private_file(const std::filesystem::path& file) {
    struct stat st{};
    // One link: a second name could be anywhere.
    return ::lstat(file.c_str(), &st) == 0 && S_ISREG(st.st_mode) && ours_alone(st) && st.st_nlink == 1;
}

bool rename_without_replacing(const std::filesystem::path& from, const std::filesystem::path& to) {
    return ::renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0;
}

void watch_for_shutdown() {
    ShutdownWatch::instance().start();
}

bool system_shutting_down() {
    return ShutdownWatch::instance().in_progress();
}

bool is_shutdown_signal(int signal) {
    return signal == SIGTERM || signal == SIGHUP;
}

}  // namespace agentdesk::platform
