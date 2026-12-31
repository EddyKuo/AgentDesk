// Portions adapted from herdr-app (Apache-2.0) and modified; see THIRD_PARTY_NOTICES.md.
#include "agentdesk/ui/float_window.hpp"

#include <algorithm>
#include <cmath>

#include <nlohmann/json.hpp>

namespace agentdesk::ui::float_window {

using Json = nlohmann::json;

Point shown_at(std::optional<Point> place, Size size, Size view) {
    const Point at = place.value_or(Point{(view.w - size.w) / 2, (view.h - size.h) / 2});
    // The upper limit first: in a view smaller than kKeepShown the lower one wins.
    return {std::max(std::min(at.x, view.w - kKeepShown), kKeepShown - size.w),
            std::max(std::min(at.y, view.h - kKeepShown), 0.0f)};
}

void Drag::press(std::string key, Point pointer, Point window) {
    key_ = std::move(key);
    grab_ = {pointer.x - window.x, pointer.y - window.y};
    down_ = pointer;
    at_ = window;
    moving_ = false;
}

std::optional<Point> Drag::move(Point pointer) {
    if (key_.empty())
        return std::nullopt;
    if (!moving_ && std::max(std::abs(pointer.x - down_.x), std::abs(pointer.y - down_.y)) < kDragStart)
        return std::nullopt;
    moving_ = true;
    at_ = {pointer.x - grab_.x, pointer.y - grab_.y};
    return at_;
}

std::optional<Point> Drag::release() {
    const bool moved = moving_ && !key_.empty();
    key_.clear();
    moving_ = false;
    return moved ? std::optional(at_) : std::nullopt;
}

void Holders::hold(std::string_view key) {
    leave(key);
    order_.emplace_back(key);
}

void Holders::leave(std::string_view key) {
    std::erase(order_, key);
}

bool Handback::step(bool pressed, bool busy, bool taken) {
    owed_ = owed_ || pressed;
    if (busy || !owed_) {
        quiet_ = 0;
        return false;
    }
    // What the click opened (a text field, a dialog, another terminal) takes the keyboard a frame
    // after it was asked to: two quiet frames, so that nothing is taken back from it.
    if (!taken && ++quiet_ < 3)
        return false;
    owed_ = false;
    quiet_ = 0;
    return !taken;
}

Places parse_places(std::string_view json) {
    Places out;
    const Json file = Json::parse(json, nullptr, false);
    if (!file.is_object())
        return out;
    const auto places = file.find("places");
    if (places == file.end() || !places->is_object())
        return out;
    for (const auto& [key, at] : places->items())
        if (at.is_array() && at.size() == 2 && at[0].is_number() && at[1].is_number())
            out[key] = {at[0].get<float>(), at[1].get<float>()};
    return out;
}

std::string with_place(std::string_view json, const std::string& key, Point at) {
    Json file = Json::parse(json, nullptr, false);
    if (!file.is_object())
        file = Json::object();
    if (!file["places"].is_object())
        file["places"] = Json::object();
    file["places"][key] = {std::lround(at.x), std::lround(at.y)};
    return file.dump(2, ' ', false, Json::error_handler_t::replace) + "\n";
}

}  // namespace agentdesk::ui::float_window
