// The Files / Changes worker on Windows: tasks plus a change notification on the shown folder.
#include <windows.h>

#include "app_internal.hpp"

namespace agentdesk::desktop {
namespace detail {

void SidePanels::run(std::stop_token st) {
    std::string watching;
    HANDLE change = INVALID_HANDLE_VALUE;
    while (!st.stop_requested()) {
        Task task;
        std::string want;
        {
            std::unique_lock lock(mutex);
            const auto work = [&] { return !tasks_.empty() || (!watching_ && !to_watch().empty()); };
            if (watching_)
                cv_.wait_for(lock, st, std::chrono::milliseconds(150), work);
            else
                cv_.wait(lock, st, work);
            if (st.stop_requested())
                break;
            want = to_watch();
            watching_ = !want.empty();
            if (!tasks_.empty()) {
                task = std::move(tasks_.front());
                tasks_.pop_front();
            }
        }
        if (want != watching) {
            if (change != INVALID_HANDLE_VALUE)
                ::FindCloseChangeNotification(change);
            change = INVALID_HANDLE_VALUE;
            try {
                if (!want.empty())
                    change = ::FindFirstChangeNotificationW(
                        platform::to_wide(want).c_str(), TRUE,
                        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                            FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);
            } catch (const std::exception&) {  // not watched; the 10 s refresh still runs
            }
            watching = want;
        }
        if (change != INVALID_HANDLE_VALUE && ::WaitForSingleObject(change, 0) == WAIT_OBJECT_0) {
            ::FindNextChangeNotification(change);
            folder_changed();
        }
        if (task.fn) {
            try {
                task.fn();
            } catch (const std::exception& e) {
                task_failed(task.panel, e.what());
            } catch (...) {
                task_failed(task.panel, "unexpected error");
            }
            if (wake)
                wake();
        }
    }
    if (change != INVALID_HANDLE_VALUE)
        ::FindCloseChangeNotification(change);
}

}  // namespace detail
}  // namespace agentdesk::desktop
