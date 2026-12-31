// The updater's schedule and state (see update_checker.hpp).
// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/update_checker.hpp"

#include <utility>

#include "agentdesk/ui/telemetry.hpp"
#include "system_process.hpp"

namespace agentdesk::ui::updates {

std::optional<std::string> Checker::available(const State& s) {
    if (!s.offer || (s.ready && !newer(s.offer->version, *s.ready)))
        return std::nullopt;
    return s.offer->version;
}

Checker::View Checker::view() const {
    std::lock_guard lock(mutex_);
    View v;
    v.mode = state_.mode;
    v.ready = state_.ready;
    v.available = available(state_);
    v.downloading = state_.downloading;
    v.error = state_.error;
    v.checks = state_.checks;
    v.checking = state_.checking || state_.manual_check;
    v.checked = state_.checked;
    v.check_failed = state_.check_failed;
    return v;
}

void Checker::changed() const {
    if (setup_.wake)
        setup_.wake();
}

void Checker::set_mode(Mode mode) {
    {
        std::lock_guard lock(mutex_);
        if (state_.mode == mode)
            return;
        state_.mode = mode;
        state_.refresh = mode != Mode::kOff;
    }
    wake_.notify_all();
}

void Checker::start(Setup setup) {
    setup_ = std::move(setup);
    std::lock_guard lock(mutex_);
    state_.checks = true;
    state_.refresh = false;
}

Checker::Answer Checker::check_now() {
    {
        std::lock_guard lock(mutex_);
        if (!state_.checks)
            return Answer::kNoChecks;
        if (state_.checking)
            return Answer::kStarted;
        state_.manual_check = true;
    }
    wake_.notify_all();
    return Answer::kStarted;
}

Checker::Answer Checker::download() {
    {
        std::lock_guard lock(mutex_);
        if (!state_.checks)
            return Answer::kNoChecks;
        if (!available(state_))
            return Answer::kNothing;
        if (state_.downloading)
            return Answer::kStarted;
        state_.download = state_.offer;
        state_.downloading = true;
        state_.error.reset();
    }
    wake_.notify_all();
    return Answer::kStarted;
}

Checker::Action Checker::next_action(std::chrono::steady_clock::time_point deadline) {
    std::unique_lock lock(mutex_);
    for (;;) {
        if (state_.download)
            return {std::exchange(state_.download, std::nullopt), true};
        const bool due = state_.mode != Mode::kOff &&
                         (state_.refresh || std::chrono::steady_clock::now() >= deadline);
        if (state_.manual_check || due) {
            const bool manual = std::exchange(state_.manual_check, false);
            state_.refresh = false;
            state_.checking = true;
            return {std::nullopt, manual};
        }
        if (state_.mode == Mode::kOff)
            wake_.wait(lock);
        else
            wake_.wait_until(lock, deadline);
    }
}

void Checker::run(std::chrono::seconds first) {
    using Clock = std::chrono::steady_clock;
    if (refresh_ready())
        changed();
    auto deadline = Clock::now() + first;
    for (;;) {
        const Action next = next_action(deadline);
        if (next.download) {
            std::string error;
            if (!stage(*next.download, true, &error))
                telemetry::count("app_update_failed");
        } else {
            changed();
            deadline = Clock::now() + check(next.manual);
        }
        changed();
    }
}

std::chrono::seconds Checker::check(bool manual) {
    // Switched off half way: the rest of a look nobody asked for is left out.
    const auto allowed = [&] {
        std::lock_guard lock(mutex_);
        return manual || state_.mode != Mode::kOff;
    };
    bool succeeded = true;
    if (std::string error; setup_.app && allowed() && !check_app(&error)) {
        telemetry::count("app_update_failed");
        succeeded = false;
    }
    if (setup_.check_core && allowed() && !setup_.check_core())
        succeeded = false;
    std::lock_guard lock(mutex_);
    if (manual || state_.mode != Mode::kOff) {
        state_.checked = checked_at(succeeded, detail::unix_now());
        state_.check_failed = !succeeded;
    }
    state_.checking = false;
    return succeeded ? kEvery : kRetry;
}

bool Checker::check_app(std::string* error) {
    std::optional<Release> release;
    if (!latest_app(setup_.releases, setup_.running, &release, error))
        return false;
    refresh_ready();
    {
        std::lock_guard lock(mutex_);
        if (state_.applied)
            return true;
        const auto version = [](const std::optional<Release>& r) { return r ? r->version : std::string(); };
        if (version(state_.offer) != version(release))
            state_.error.reset();  // it was about another version
        state_.offer = release;
        if (state_.mode != Mode::kAuto || state_.downloading || !available(state_))
            return true;
        state_.downloading = true;
    }
    changed();
    return stage(*release, false, error);
}

bool Checker::stage(const Release& release, bool manual, std::string* error) {
    const auto wanted = [&] {
        std::lock_guard lock(mutex_);
        return !state_.applied && (manual || state_.mode == Mode::kAuto);
    };
    const bool done = !wanted() || stage_release(*setup_.app, release, wanted, error);
    if (done)
        refresh_ready();
    std::lock_guard lock(mutex_);
    state_.downloading = false;
    state_.error = done ? std::nullopt : std::optional<std::string>(*error);
    return done;
}

std::optional<std::string> Checker::refresh_ready() {
    if (!setup_.app)
        return std::nullopt;
    auto ready = verified_stage(*setup_.app);
    std::lock_guard lock(mutex_);
    if (!state_.applied)
        state_.ready = std::move(ready);
    return state_.ready;
}

void Checker::set_applied() {
    std::lock_guard lock(mutex_);
    state_.ready.reset();
    state_.applied = true;
}

}  // namespace agentdesk::ui::updates
