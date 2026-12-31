// vt_probe: runs inside a pseudoconsole and plays the role of an agent CLI.
//   vt_probe query   -> sends "OSC 7501 ; ?" then "CSI c", records every byte that comes back on
//                       stdin for up to 3 s and prints "PROBE-REPLY:<hex>" on one line.
//   vt_probe report  -> prints an OSC 7501 working report, then "PROBE-DONE".
//   vt_probe startup -> asks a question under an id before it reports itself; Enter answers it, then
//                       it is idle and behaves like echo.
//   vt_probe echo    -> echoes stdin lines as "PROBE-ECHO:<hex>" until "quit".
//   vt_probe mouse   -> turns on SGR click reporting, then behaves like echo.
//   vt_probe image   -> asks whether the terminal shows images, shows one drawn at the cursor and one in
//                       placeholder cells, prints "IMAGE-REPLY:<hex>" (every answer), then behaves
//                       like echo.
//   vt_probe size    -> keeps printing "SIZE <cols> <rows>" of the console it sees.
//   vt_probe resume [A] [B] -> prints "RESUME <hex A> <hex B> IN <folder name>", then obeys lines:
//                       "set" reports `vt_probe resume "back again" it's;"$x"` as the command that
//                       brings it back (OSC 7577), "bad" another one with a wrong mac, "clear" takes it
//                       back, "token" prints the terminal's token (tests only), "quit" ends. It answers
//                       each with "DID <line>".
//   vt_probe crash   -> exits with 0xC0000005 (access violation) after 300 ms.
//   vt_probe counter -> prints "COUNT n" every 200 ms until killed.
//   vt_probe flood [seconds=5] [bytes_per_sec=1048576] -> numbered lines, then "FLOOD-DONE <n>".
// Used by S1-5 (inbox vs bundled ConPTY), the integration tests and the QA tools. The console
// handling per system is in vt_probe_win.cpp / vt_probe_posix.cpp.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

#include "agentdesk/platform/system.hpp"
#include "agentdesk/platform/text.hpp"
#include "agentdesk/terminal/resume_report.hpp"
#include "vt_probe_os.hpp"

namespace vt_probe {

namespace platform = agentdesk::platform;
namespace terminal = agentdesk::terminal;

namespace {

std::string to_hex(std::string_view bytes) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    for (const char c : bytes) {
        const auto u = static_cast<unsigned char>(c);
        out.push_back(kDigits[u >> 4]);
        out.push_back(kDigits[u & 0xF]);
    }
    return out;
}

int run_query() {
    write_out("\x1b]7501;?\x1b\\\x1b[c");
    // The DA1 reply ends with 'c'; keep reading a little longer to catch late replies.
    const std::string got = read_until(std::chrono::steady_clock::now() + std::chrono::seconds(3));
    write_out("\r\nPROBE-REPLY:" + to_hex(got) + "\r\n");
    return 0;
}

int run_report() {
    write_out("\x1b]7501;state=working:app=vtprobe:progress=10\x1b\\");
    write_out("\x1b]7501;state=blocked:kind=question\x07");
    write_out("PROBE-DONE\r\n");
    sleep_ms(300);  // give the host a moment to read before the pseudoconsole closes
    return 0;
}

std::string base64(std::string_view bytes) {
    static constexpr char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    for (std::size_t i = 0; i < bytes.size(); i += 3) {
        const auto at = [&](std::size_t k) {
            return i + k < bytes.size() ? static_cast<unsigned char>(bytes[i + k]) : 0u;
        };
        const unsigned v = (at(0) << 16) | (at(1) << 8) | at(2);
        for (std::size_t k = 0; k < 4; ++k)
            out += k > bytes.size() - i ? '=' : kDigits[(v >> (18 - 6 * k)) & 63];
    }
    return out;
}

// An OSC 7577 report; `fields` come between the time and the mac.
void report_resume(const std::string& fields, bool valid) {
    const std::string token = platform::env_var(terminal::kResumeTokenVariable).value_or("none");
    const auto now =
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch());
    const std::string body = "pid=" + std::to_string(platform::current_pid()) +
                             ":time=" + std::to_string(now.count()) + ":" + fields;
    write_out("\x1b]7577;" + body + ":mac=" +
              terminal::resume_mac(body, valid ? token : "another token", platform::sha256_hex) + "\x1b\\");
}

int run_resume(const std::string& a, const std::string& b) {
    const std::string self = platform::to_utf8(platform::executable_path().native());
    const auto command = [&](std::string_view arg) {
        return "argv=" + base64(self) + "," + base64("resume") + "," + base64(arg) + "," +
               base64("it's;\"$x\"");
    };
    write_out("RESUME " + to_hex(a) + " " + to_hex(b) + " IN " +
              platform::to_utf8(std::filesystem::current_path().filename().native()) + "\r\n");
    for (;;) {
        std::string line = read_until(std::chrono::steady_clock::now() + std::chrono::seconds(60), "\r");
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
            line.pop_back();
        // The terminal's own answers to queries may come before the words.
        const auto said = [&](const char* word) {
            if (!line.ends_with(word))
                return false;
            line = word;
            return true;
        };
        if (said("set"))
            report_resume(command("back again"), true);
        else if (said("bad"))
            report_resume(command("planted"), false);
        else if (said("clear"))
            report_resume("clear=1", true);
        else if (said("token"))
            write_out("TOKEN " + platform::env_var(terminal::kResumeTokenVariable).value_or("none") + "\r\n");
        else if (said("quit"))
            return 0;
        else
            continue;
        write_out("DID " + line + "\r\n");
    }
}

int run_echo(std::chrono::seconds patience = std::chrono::seconds(10)) {
    for (;;) {
        const std::string got = read_until(std::chrono::steady_clock::now() + patience, "\r");
        if (got.empty()) {
            return 1;
        }
        write_out("PROBE-ECHO:" + to_hex(got) + "\r\n");
        if (got.find("quit") != std::string::npos) {
            return 0;
        }
    }
}

// A picture of `width` x `height` RGB pixels: red grows to the right, green downwards, in a white frame.
std::string test_picture(int width, int height) {
    std::string out;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            const bool frame = x < 4 || y < 4 || x >= width - 4 || y >= height - 4;
            out.push_back(static_cast<char>(frame ? 255 : 255 * x / width));
            out.push_back(static_cast<char>(frame ? 255 : 255 * y / height));
            out.push_back(static_cast<char>(frame ? 255 : 96));
        }
    return out;
}

// An image command, its data in the pieces of at most 4096 bytes the protocol asks for.
std::string image_command(const std::string& keys, const std::string& data) {
    const std::string text = base64(data);
    std::string out;
    for (std::size_t at = 0; at < text.size(); at += 4096) {
        const bool more = at + 4096 < text.size();
        out += "\x1b_G" + (at == 0 ? keys + "," : std::string()) + "m=" + (more ? "1" : "0") + ";" +
               text.substr(at, 4096) + "\x1b\\";
    }
    return out;
}

int run_image() {
    // The question programs ask first; the answer to DA1 comes after it, or alone.
    write_out("\x1b_Gi=31,s=1,v=1,a=q,t=d,f=24;AAAA\x1b\\\x1b[16t\x1b[c");
    std::string got = read_until(std::chrono::steady_clock::now() + std::chrono::seconds(3), "c");
    // C=1 leaves the cursor where it is, as full-screen programs ask; the text goes below it.
    write_out("DIRECT\r\n" + image_command("a=T,f=24,s=160,v=80,i=1,c=16,r=4,C=1", test_picture(160, 80)) +
              "\r\n\r\n\r\n\r\n");
    write_out("CELLS\r\n" + image_command("a=T,U=1,f=24,s=640,v=320,i=2,c=16,r=4", test_picture(640, 320)));
    static constexpr const char* kRows[] = {"\xCC\x85", "\xCC\x8D", "\xCC\x8E", "\xCC\x90"};
    for (const char* row : kRows) {
        write_out(std::string("\x1b[38;5;2m\xF4\x8E\xBB\xAE") + row + "\xCC\x85");
        for (int col = 1; col < 16; ++col)
            write_out("\xF4\x8E\xBB\xAE");
        write_out("\x1b[m\r\n");
    }
    got += read_until(std::chrono::steady_clock::now() + std::chrono::seconds(3), "i=2;OK\x1b\\");
    write_out("IMAGE-REPLY:" + to_hex(got) + "\r\n");
    return run_echo(std::chrono::seconds(60));
}

// Writes numbered 64-byte lines at `bytes_per_sec` for `seconds`, then "FLOOD-DONE <lines>".
int run_flood(int seconds, long long bytes_per_sec) {
    constexpr int kLine = 64;
    const long long lines_per_tick = std::max<long long>(1, bytes_per_sec / kLine / 20);  // 50 ms ticks
    const auto start = std::chrono::steady_clock::now();
    long long n = 0;
    std::string block;
    char line[kLine + 1];
    for (int tick = 0; tick < seconds * 20; ++tick) {
        block.clear();
        for (long long i = 0; i < lines_per_tick; ++i, ++n) {
            std::snprintf(line, sizeof(line), "L%010lld %-49s\r\n", n,
                          "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLM");
            block.append(line, kLine);
        }
        write_out(block);
        const auto next = start + std::chrono::milliseconds(50 * (tick + 1));
        const auto now = std::chrono::steady_clock::now();
        if (next > now)
            sleep_ms(static_cast<unsigned>(
                std::chrono::duration_cast<std::chrono::milliseconds>(next - now).count()));
    }
    write_out("FLOOD-DONE " + std::to_string(n) + "\r\n");
    sleep_ms(300);
    return 0;
}

}  // namespace

// The modes after the system's entry point has set up the console.
int run(std::string_view mode, const std::string& arg2, const std::string& arg3) {
    if (mode == "query")
        return run_query();
    if (mode == "report")
        return run_report();
    if (mode == "startup") {
        write_out("\x1b]7501;state=blocked:app=vtprobe:kind=permission:id=startup/trust\x1b\\TRUST?\r\n");
        read_until(std::chrono::steady_clock::now() + std::chrono::seconds(60), "\r");
        write_out("\x1b]7501;state=clear:id=startup/trust\x1b\\\x1b]7501;state=idle:app=vtprobe\x1b\\");
        return run_echo();
    }
    if (mode == "echo")
        return run_echo();
    if (mode == "mouse") {  // asks for click reporting (SGR), then echoes input like "echo"
        write_out("\x1b[?1000h\x1b[?1006h");
        return run_echo();
    }
    if (mode == "image")
        return run_image();
    if (mode == "resume")
        return run_resume(arg2, arg3);
    if (mode == "size") {  // QA-04: report the console size the child actually sees
        for (;;) {
            int cols = 0;
            int rows = 0;
            console_size(cols, rows);
            write_out("\r\x1b[2KSIZE " + std::to_string(cols) + " " + std::to_string(rows));
            sleep_ms(100);
        }
    }
    if (mode == "crash") {  // fault case: dies like an access violation after a short delay
        write_out("CRASHING\r\n");
        sleep_ms(300);
        crash();
    }
    if (mode == "counter") {  // QA-05: "COUNT n" every 200 ms until killed
        for (long long n = 1;; ++n) {
            write_out("COUNT " + std::to_string(n) + "\r\n");
            sleep_ms(200);
        }
    }
    if (mode == "flood") {
        const int seconds = arg2.empty() ? 5 : std::atoi(arg2.c_str());
        const long long rate = arg3.empty() ? 1024 * 1024 : std::atoll(arg3.c_str());
        return run_flood(seconds, rate);
    }
    write_out("usage: vt_probe query|report|startup|echo\r\n");
    return 2;
}

}  // namespace vt_probe
