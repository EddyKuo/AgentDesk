#pragma once

// What a terminal is called when a program asks: TERM_PROGRAM and TERM_PROGRAM_VERSION in its
// environment, and the answer to XTVERSION. Programs switch features such as images on by a list of
// names they know, and AgentDesk is on none of them, so it gives the name of the terminal it behaves
// like (ADR-51), as terminals have always done with TERM=xterm-256color.

namespace agentdesk::terminal {

inline constexpr const char* kProgramName = "ghostty";
inline constexpr const char* kProgramVersion = "1.3.2";

}  // namespace agentdesk::terminal
