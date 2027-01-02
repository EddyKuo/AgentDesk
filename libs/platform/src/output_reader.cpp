// OutputReader (process.hpp): the same on every system, built with each platform's library.
#include <algorithm>

#include "agentdesk/platform/process.hpp"

namespace agentdesk::platform {

namespace {

constexpr std::size_t kChunk = 64u * 1024u;

void append_up_to(std::string& to, const std::string& chunk, std::size_t max) {
    if (to.size() < max)
        to.append(chunk, 0, max - to.size());
}

}  // namespace

OutputReader::OutputReader(Process& child, std::size_t max)
    : child_(child),
      out_thread_([this, max] {
          while (const auto chunk = child_.read_some(kChunk))
              append_up_to(out, *chunk, max);
      }),
      err_thread_([this, max] {
          while (const auto chunk = child_.read_some_stderr(kChunk))
              append_up_to(err, *chunk, max);
      }) {}

OutputReader::~OutputReader() {
    finish();
}

void OutputReader::finish() {
    child_.finish_reading();
    if (out_thread_.joinable())
        out_thread_.join();
    if (err_thread_.joinable())
        err_thread_.join();
}

}  // namespace agentdesk::platform
