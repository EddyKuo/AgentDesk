#pragma once

// Job Objects: a process and everything it starts, ended together.

#include <windows.h>

#include <utility>

#include "agentdesk/platform/win/unique_handle.hpp"

namespace agentdesk::platform::win {

// A job manages lifetime only; it is not a security sandbox. The classes below only say how it is
// made, so any of them can be kept as a Job.
class Job {
public:
    void assign(HANDLE process) const;     // throws on failure
    void terminate(UINT exit_code) const;  // kills every process in the job
    [[nodiscard]] DWORD active_processes() const;
    [[nodiscard]] HANDLE get() const noexcept { return job_.get(); }

protected:
    explicit Job(UniqueHandle job) : job_(std::move(job)) {}
    static UniqueHandle create(DWORD limit_flags);

private:
    UniqueHandle job_;
};

// Ends every process in it when its last handle closes. Breakaway is deliberately NOT allowed
// (design doc 3.2).
class KillOnCloseJob : public Job {
public:
    KillOnCloseJob();
    // agent-host's handover (design doc 7.4 OQ-09): a job another host created and duplicated
    // into this process. Throws unless it still kills its processes when closed.
    explicit KillOnCloseJob(UniqueHandle existing);
};

// Only terminate() ends its processes: closing it leaves them running. A program in it that wants
// out (breakaway) gets out, as if there were no job.
class TreeJob : public Job {
public:
    TreeJob();
};

}  // namespace agentdesk::platform::win
