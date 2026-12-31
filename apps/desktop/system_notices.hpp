#pragma once

// Notifications in the system's own place (Action Center on Windows, Notification Center on macOS)
// instead of the window's corner. win/system_notices_win.cpp and macos/system_notices_macos.mm
// implement them; CMake builds one. Nothing is set up before the first post(), and every call to
// the system's service runs on a thread of its own, because it can wait for that service.

#include <functional>
#include <string>
#include <vector>

namespace agentdesk::desktop::system_notices {

struct Notice {
    std::string tag;  // a newer one with the same tag replaces the older
    std::string title;
    std::string body;
};

// `wake` is called, from any thread, when there is a click or a failure to take.
void start(std::function<void()> wake);
// Silent: AgentDesk plays its own sounds.
void post(Notice notice);
void withdraw(std::string tag);
// The tags of the notifications clicked, and those that could not be shown, since the last call.
// Clicks may name one from an earlier run.
std::vector<std::string> take_clicks();
struct Failure {
    std::string tag;
    std::string reason;
};
std::vector<Failure> take_failures();
// Whether the system may ask for permission the first time (Settings says so).
bool asks_permission();

}  // namespace agentdesk::desktop::system_notices
