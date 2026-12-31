// system_notices.hpp on Windows: toast notifications through WinRT.
#include <windows.h>

#include <condition_variable>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>
#include <variant>

#pragma warning(push, 0)
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>
#pragma warning(pop)

#include "agentdesk/platform/win/error.hpp"
#include "system_notices.hpp"

namespace agentdesk::desktop::system_notices {

namespace {

namespace win = platform::win;
using winrt::Windows::Data::Xml::Dom::XmlDocument;
using winrt::Windows::UI::Notifications::NotificationSetting;
using winrt::Windows::UI::Notifications::ToastNotification;
using winrt::Windows::UI::Notifications::ToastNotificationManager;
using winrt::Windows::UI::Notifications::ToastNotifier;

// The identity Windows files the notifications under. The process does not take it on itself: the
// taskbar would then no longer match its window to a pinned agent-ui.exe.
constexpr wchar_t kAppId[] = L"org.agentdesk.AgentDesk";
constexpr wchar_t kGroup[] = L"agentdesk";

// Clicks arrive on the system's threads and failures on the worker; the window's thread takes both.
struct Shared {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::variant<Notice, std::string>> queue;  // to show, or a tag to take down
    std::vector<std::string> clicks;
    std::vector<Failure> failures;
    std::function<void()> wake;
    bool running = false;
};

// Never destroyed: the worker is detached and the system may still report a click while the
// process ends.
Shared& shared() {
    static Shared& s = *new Shared;
    return s;
}

template <typename T>
void report(std::vector<T> Shared::* list, T item) {
    std::function<void()> wake;
    {
        std::lock_guard lock(shared().mutex);
        (shared().*list).push_back(std::move(item));
        wake = shared().wake;
    }
    if (wake)
        wake();
}

// Lets an app without a Start menu shortcut show notifications, under its name.
void register_app_id() {
    const std::wstring key = std::wstring(L"Software\\Classes\\AppUserModelId\\") + kAppId;
    constexpr wchar_t kName[] = L"AgentDesk";
    const LSTATUS r = ::RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), L"DisplayName", REG_SZ, kName, sizeof kName);
    if (r != ERROR_SUCCESS)
        throw std::system_error(static_cast<int>(r), std::system_category(),
                                "cannot register AgentDesk for notifications");
}

XmlDocument document(const Notice& n) {
    XmlDocument doc;
    const auto toast = doc.CreateElement(L"toast");
    doc.AppendChild(toast);
    const auto visual = doc.CreateElement(L"visual");
    toast.AppendChild(visual);
    const auto binding = doc.CreateElement(L"binding");
    binding.SetAttribute(L"template", L"ToastGeneric");
    visual.AppendChild(binding);
    for (const std::string& text : {n.title, n.body}) {
        if (text.empty())
            continue;
        const auto element = doc.CreateElement(L"text");
        element.InnerText(win::to_wide(text));  // set as text, never parsed as markup
        binding.AppendChild(element);
    }
    const auto audio = doc.CreateElement(L"audio");
    audio.SetAttribute(L"silent", L"true");
    toast.AppendChild(audio);
    return doc;
}

const char* why_off(NotificationSetting setting) {
    switch (setting) {
        case NotificationSetting::Enabled:
            return nullptr;
        case NotificationSetting::DisabledForApplication:
            return "Windows Settings has notifications turned off for AgentDesk";
        case NotificationSetting::DisabledForUser:
            return "Windows Settings has notifications turned off";
        default:
            return "Windows does not allow notifications here (group policy)";
    }
}

class Center {
public:
    void show(const Notice& n) {
        if (!notifier_) {
            register_app_id();
            notifier_ = ToastNotificationManager::CreateToastNotifier(kAppId);
        }
        ToastNotification toast(document(n));
        // Windows cuts tags at 64 characters; ours are shorter.
        toast.Tag(win::to_wide(n.tag));
        toast.Group(kGroup);
        toast.ExpiresOnReboot(true);  // only this run can follow a click
        toast.Activated([tag = n.tag](const auto&, const auto&) { report(&Shared::clicks, tag); });
        // Showing one with the tag of another replaces it.
        notifier_->Show(toast);
        shown_.insert_or_assign(n.tag, toast);
        // Only known for certain once one was shown: a new app has no setting before that.
        if (const char* off = why_off(notifier_->Setting()))
            throw std::runtime_error(off);
    }

    void withdraw(const std::string& tag) {
        const auto it = shown_.find(tag);
        if (it == shown_.end())
            return;
        shown_.erase(it);
        try {
            ToastNotificationManager::History().Remove(win::to_wide(tag), kGroup, kAppId);
        } catch (const winrt::hresult_error&) {
            // Already gone (clicked, dismissed or cleared by the person).
        }
    }

private:
    std::optional<ToastNotifier> notifier_;
    std::map<std::string, ToastNotification> shown_;  // held so their clicks still arrive
};

std::string message(const winrt::hresult_error& e) {
    return win::to_utf8(std::wstring_view(e.message()));
}

void work() {
    winrt::init_apartment(winrt::apartment_type::multi_threaded);
    Center center;
    for (;;) {
        std::vector<std::variant<Notice, std::string>> todo;
        {
            std::unique_lock lock(shared().mutex);
            shared().changed.wait(lock, [] { return !shared().queue.empty(); });
            todo = std::exchange(shared().queue, {});
        }
        for (const auto& item : todo) {
            const auto* n = std::get_if<Notice>(&item);
            const std::string& tag = n != nullptr ? n->tag : std::get<std::string>(item);
            try {
                if (n != nullptr)
                    center.show(*n);
                else
                    center.withdraw(std::get<std::string>(item));
            } catch (const winrt::hresult_error& e) {
                report(&Shared::failures, Failure{tag, message(e)});
            } catch (const std::exception& e) {
                report(&Shared::failures, Failure{tag, e.what()});
            }
        }
    }
}

void enqueue(std::variant<Notice, std::string> item) {
    Shared& s = shared();
    {
        std::lock_guard lock(s.mutex);
        s.queue.push_back(std::move(item));
        if (!std::exchange(s.running, true))
            std::thread(work).detach();
    }
    s.changed.notify_one();
}

}  // namespace

void start(std::function<void()> wake) {
    std::lock_guard lock(shared().mutex);
    shared().wake = std::move(wake);
}

void post(Notice notice) {
    enqueue(std::move(notice));
}

void withdraw(std::string tag) {
    enqueue(std::move(tag));
}

std::vector<std::string> take_clicks() {
    std::lock_guard lock(shared().mutex);
    return std::exchange(shared().clicks, {});
}

std::vector<Failure> take_failures() {
    std::lock_guard lock(shared().mutex);
    return std::exchange(shared().failures, {});
}

bool asks_permission() {
    return false;
}

}  // namespace agentdesk::desktop::system_notices
