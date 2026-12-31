// Run from an AgentDesk terminal, the tests inherit the variables that point at that terminal's own
// agent-host. Without them the test programs reach only the hosts the tests start.
#include <gtest/gtest.h>

#include "agentdesk/platform/system.hpp"

namespace {

class CleanEnvironment : public testing::Environment {
public:
    void SetUp() override {
        for (const char* name : {"AGENTDESK_CTL", "AGENTDESK_DATA_DIR", "AGENTDESK_PIPE", "AGENTDESK_SESSION_ID"})
            agentdesk::platform::unset_env_var(name);
    }
};

[[maybe_unused]] const testing::Environment* const kEnvironment =
    testing::AddGlobalTestEnvironment(new CleanEnvironment);

}  // namespace
