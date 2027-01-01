#include "dev_options.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <utility>

#include "agentdesk/platform/text.hpp"

namespace agentdesk::desktop {
namespace {

std::filesystem::path as_path(const std::string& utf8) {
    return std::filesystem::path(platform::to_wide(utf8));
}

// The ';' separated parts that are not empty.
std::vector<std::string> parts_of(const std::string& all) {
    std::vector<std::string> out;
    for (std::size_t p = 0; p <= all.size();) {
        const auto q = std::min(all.find(';', p), all.size());
        if (q > p)
            out.push_back(all.substr(p, q - p));
        p = q + 1;
    }
    return out;
}

}  // namespace

DevOptions parse_dev_options(const std::vector<std::string>& args) {
    DevOptions o;
    const std::map<std::string, std::function<void(const std::string&)>> options = {
        {"--start", [&](const std::string& v) { o.start_profile = v; }},
        {"--exit-after-ms", [&](const std::string& v) { o.exit_after_ms = std::stoll(v); }},
        {"--report", [&](const std::string& v) { o.report = as_path(v); }},
        {"--pipe", [&](const std::string& v) { o.pipe = v; }},
        {"--run",
         [&](const std::string& v) {
             for (auto& command : parts_of(v))
                 o.run.push_back(std::move(command));
         }},
        {"--input", [&](const std::string& v) { o.input = v; }},
        {"--screenshot", [&](const std::string& v) { o.screenshot = as_path(v); }},
        {"--lang", [&](const std::string& v) { o.language = v; }},
    };
    for (std::size_t i = 0; i + 1 < args.size(); ++i)
        if (const auto it = options.find(args[i]); it != options.end())
            it->second(args[++i]);
    return o;
}

}  // namespace agentdesk::desktop
