// Job objects: creating, checking (after a handover) and using them.
#include "agentdesk/platform/win/job.hpp"

#include <stdexcept>

#include "agentdesk/platform/win/error.hpp"

namespace agentdesk::platform::win {

UniqueHandle Job::create(DWORD limit_flags) {
    UniqueHandle job(::CreateJobObjectW(nullptr, nullptr));
    if (!job) {
        throw_last_error("CreateJobObjectW");
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    info.BasicLimitInformation.LimitFlags = limit_flags;
    if (!::SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &info, sizeof(info))) {
        throw_last_error("SetInformationJobObject");
    }
    return job;
}

KillOnCloseJob::KillOnCloseJob() : Job(create(JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)) {}

KillOnCloseJob::KillOnCloseJob(UniqueHandle existing) : Job(std::move(existing)) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    if (get() == nullptr || get() == INVALID_HANDLE_VALUE ||
        !::QueryInformationJobObject(get(), JobObjectExtendedLimitInformation, &info, sizeof(info),
                                     nullptr)) {
        throw_last_error("QueryInformationJobObject(handed over job)");
    }
    if ((info.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE) == 0 ||
        (info.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_BREAKAWAY_OK) != 0) {
        throw std::runtime_error("handed over job does not kill its processes on close");
    }
}

TreeJob::TreeJob() : Job(create(JOB_OBJECT_LIMIT_BREAKAWAY_OK)) {}

void Job::assign(HANDLE process) const {
    if (!::AssignProcessToJobObject(job_.get(), process)) {
        throw_last_error("AssignProcessToJobObject");
    }
}

void Job::terminate(UINT exit_code) const {
    if (!::TerminateJobObject(job_.get(), exit_code)) {
        throw_last_error("TerminateJobObject");
    }
}

DWORD Job::active_processes() const {
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
    if (!::QueryInformationJobObject(job_.get(), JobObjectBasicAccountingInformation, &info, sizeof(info),
                                     nullptr)) {
        throw_last_error("QueryInformationJobObject");
    }
    return info.ActiveProcesses;
}

}  // namespace agentdesk::platform::win
