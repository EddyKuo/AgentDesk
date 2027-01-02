#pragma once

#include <atomic>
#include <mutex>
#include <optional>

#include <sys/types.h>

#include "agentdesk/platform/process.hpp"
#include "posix_util.hpp"

namespace agentdesk::platform {

struct Process::Impl {
    pid_t pid = -1;
    bool own_group = false;        // signals go to the child's process group
    bool end_with_parent = false;  // ~Process ends it
    posix::UniqueFd in_write;  // child's stdin
    posix::UniqueFd out_read;  // child's stdout (and stderr when merged)
    posix::UniqueFd err_read;  // child's stderr, with pipe_stderr
    std::mutex mutex;
    std::optional<int> exit_code;
    // finish_reading(): closing stop_write wakes the reads waiting on stop_read.
    std::atomic<bool> finishing{false};
    posix::UniqueFd stop_read;
    posix::UniqueFd stop_write;
    std::optional<std::size_t> out_left;  // what may still be read after that, per pipe
    std::optional<std::size_t> err_left;

    std::optional<std::string> read(int fd, std::optional<std::size_t>& left, std::size_t max);

    // Reaps the child without blocking; true once it has exited.
    bool poll_exit();
    void signal(int sig) const;
};

}  // namespace agentdesk::platform
