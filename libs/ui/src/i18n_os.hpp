#pragma once
// The system's interface languages, behind which the shared i18n code picks one (ADR-30).
#include <string>
#include <vector>

namespace agentdesk::ui::i18n_os {

// BCP 47 tags ("zh-Hant-TW", "ja-JP", "en-US") in the person's order of preference.
std::vector<std::string> preferred_language_tags();

}  // namespace agentdesk::ui::i18n_os
