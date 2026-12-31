// Images in the terminal (kitty graphics protocol): what a program sends, what it is answered, and
// where the image is after the screen moved.
#include <algorithm>
#include <cstdint>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "agentdesk/terminal/base64.hpp"
#include "agentdesk/terminal/vt_engine.hpp"

using agentdesk::terminal::append_utf8;
using agentdesk::terminal::base64_encode;
using agentdesk::terminal::EngineEvents;
using agentdesk::terminal::ImageFileRequest;
using agentdesk::terminal::ImageFormat;
using agentdesk::terminal::ImagePlacement;
using agentdesk::terminal::kImagePlaceholder;
using agentdesk::terminal::kMaxImagesBytes;
using agentdesk::terminal::VtEngine;
using agentdesk::terminal::VtEngineOptions;

namespace {

// 10 rows of 40 cells, each 10 x 20 pixels.
VtEngineOptions options() {
    VtEngineOptions o;
    o.rows = 10;
    o.cols = 40;
    return o;
}

std::string command(const std::string& keys, std::string_view data = {}) {
    return "\x1b_G" + keys + (data.empty() ? "" : ";" + base64_encode(data)) + "\x1b\\";
}

// The start of a PNG file: enough for the terminal, which leaves decoding to the window.
std::string png(std::uint32_t width, std::uint32_t height) {
    std::string out("\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16);
    for (const std::uint32_t v : {width, height})
        for (int shift = 24; shift >= 0; shift -= 8)
            out.push_back(static_cast<char>((v >> shift) & 0xFFu));
    out += std::string("\x08\x06\0\0\0crc!", 9);
    return out;
}

// Transmits a PNG and shows it at the cursor.
std::string show(const std::string& keys, std::uint32_t width, std::uint32_t height) {
    return command("a=T,f=100," + keys, png(width, height));
}

std::string placeholder(std::initializer_list<char32_t> marks) {
    std::string out;
    append_utf8(out, kImagePlaceholder);
    for (const char32_t m : marks)
        append_utf8(out, m);
    return out;
}

// The part of a placement that most tests are about.
struct Box {
    int row, col, rows, cols;
    bool operator==(const Box&) const = default;
};
void PrintTo(const Box& b, std::ostream* os) {
    *os << "row " << b.row << " col " << b.col << " rows " << b.rows << " cols " << b.cols;
}
Box box(const ImagePlacement& p) {
    return {p.row, p.col, p.rows, p.cols};
}
std::vector<Box> boxes(const VtEngine& e) {
    std::vector<Box> out;
    for (const auto& p : e.snapshot().images)
        out.push_back(box(p));
    return out;
}
using Boxes = std::vector<Box>;

}  // namespace

TEST(TerminalImage, Base64BothWays) {
    for (const auto& [plain, coded] : std::vector<std::pair<std::string, std::string>>{
             {"", ""}, {"f", "Zg=="}, {"fo", "Zm8="}, {"foo", "Zm9v"}, {"\xFF\xFE", "//4="}}) {
        EXPECT_EQ(base64_encode(plain), coded);
        std::string out;
        EXPECT_TRUE(agentdesk::terminal::base64_append_decoded(out, coded));
        EXPECT_EQ(out, plain);
    }
    std::string out;
    EXPECT_TRUE(agentdesk::terminal::base64_append_decoded(out, "Zg")) << "padding is optional";
    EXPECT_FALSE(agentdesk::terminal::base64_append_decoded(out, "Zm9vZ")) << "half a byte";
    EXPECT_FALSE(agentdesk::terminal::base64_append_decoded(out, "Zm 9"));
}

TEST(TerminalImage, AQueryIsAnsweredInOrderAndKeepsNothing) {
    VtEngine e(options());
    e.feed(command("i=31,s=1,v=1,a=q,t=d,f=24", std::string(3, 'x')) + "\x1b[c");
    const std::string reply = e.take_pty_input();
    EXPECT_TRUE(reply.starts_with("\x1b_Gi=31;OK\x1b\\\x1b[?")) << reply;
    EXPECT_TRUE(e.snapshot().images.empty());
    e.feed(command("a=p,i=31"));
    EXPECT_EQ(e.take_pty_input(), "\x1b_Gi=31;ENOENT: image not found\x1b\\");
}

TEST(TerminalImage, SizeQueriesAndTheNameOfTheTerminal) {
    VtEngine e(options());
    e.feed("\x1b[14t\x1b[16t\x1b[18t");
    EXPECT_EQ(e.take_pty_input(), "\x1b[4;200;400t\x1b[6;20;10t\x1b[8;10;40t");
    e.resize(10, 40, 9, 18);
    e.feed("\x1b[16t\x1b[11t\x1b[>q");
    EXPECT_EQ(e.take_pty_input(), "\x1b[6;18;9t\x1bP>|ghostty 1.3.2\x1b\\");
    EXPECT_EQ(e.snapshot().cell_width, 9);
    EXPECT_EQ(e.snapshot().cell_height, 18);
}

TEST(TerminalImage, AnImageIsShownAtTheCursorWhichGoesToItsEnd) {
    VtEngine e(options());
    e.feed("\x1b[3;5H" + show("i=7,q=1", 35, 50));
    EXPECT_EQ(e.take_pty_input(), "");
    const auto snap = e.snapshot();
    ASSERT_EQ(snap.images.size(), 1u);
    const ImagePlacement& p = snap.images[0];
    EXPECT_EQ(box(p), (Box{2, 4, 3, 4}));
    EXPECT_EQ(p.width, 35);
    EXPECT_EQ(p.height, 50);
    EXPECT_EQ(p.src_width, 35);
    EXPECT_EQ(p.src_height, 50);
    EXPECT_EQ(snap.cursor.row, 4);
    EXPECT_EQ(snap.cursor.col, 8);
    const auto image = e.image(p.image);
    ASSERT_NE(image, nullptr);
    EXPECT_EQ(image->format, ImageFormat::kPng);
    EXPECT_EQ(image->data, png(35, 50));
    EXPECT_EQ(e.image(p.image + 1), nullptr);
}

TEST(TerminalImage, TextAfterAnImageStartsAtItsEnd) {
    VtEngine e(options());
    e.feed("ab" + show("i=1", 20, 40) + "cd" + show("i=2,C=1", 20, 40) + "ef");
    const auto snap = e.snapshot();
    EXPECT_EQ(snap.row_text(0), "ab");
    EXPECT_EQ(snap.row_text(1), "    cdef") << "the second one kept the cursor";
    // One that reaches the right edge: the cursor goes to the next line.
    e.feed("\x1b[1;30H" + show("i=3,c=20,r=2", 10, 10) + "x");
    EXPECT_EQ(e.snapshot().row_text(2), "x");
}

TEST(TerminalImage, TheSizeFollowsTheCellsAskedFor) {
    VtEngine e(options());
    const auto first = [&](const std::string& keys) {
        e.feed("\x1b[H" + command("a=d,d=A") + show("i=1,C=1," + keys, 100, 50));
        const auto images = e.snapshot().images;
        EXPECT_EQ(images.size(), 1u) << keys;
        return images.empty() ? ImagePlacement{} : images[0];
    };
    auto p = first("c=20");
    EXPECT_EQ(p.width, 200);
    EXPECT_EQ(p.height, 100);
    EXPECT_EQ(box(p), (Box{0, 0, 5, 20}));
    p = first("r=1");
    EXPECT_EQ(p.width, 40);
    EXPECT_EQ(p.height, 20);
    p = first("c=3,r=3");
    EXPECT_EQ(p.width, 30);
    EXPECT_EQ(p.height, 60);
    p = first("x=10,y=5,w=20,h=500,X=3,Y=4");
    EXPECT_EQ(p.src_x, 10);
    EXPECT_EQ(p.src_y, 5);
    EXPECT_EQ(p.src_width, 20);
    EXPECT_EQ(p.src_height, 45) << "no further than the image goes";
    EXPECT_EQ(p.x, 3);
    EXPECT_EQ(p.y, 4);
    EXPECT_EQ(box(p), (Box{0, 0, 3, 3}));
    e.take_pty_input();
    e.feed(command("a=p,i=1,x=100"));
    EXPECT_TRUE(e.take_pty_input().starts_with("\x1b_Gi=1;EINVAL"));
}

TEST(TerminalImage, DataInPiecesAndBytesInPieces) {
    const std::string file = png(20, 20) + std::string(300, 'z');
    const std::string text = base64_encode(file);
    std::string sent = "\x1b_Ga=T,f=100,i=5,m=1;" + text.substr(0, 100) + "\x1b\\";
    sent += "\x1b_Gm=1;" + text.substr(100, 200) + "\x1b\\";
    sent += "\x1b_Gm=0;" + text.substr(300) + "\x1b\\done";
    VtEngine whole(options());
    whole.feed(sent);
    VtEngine split(options());
    for (const char c : sent)
        split.feed(std::string_view(&c, 1));
    for (const VtEngine* e : {&whole, &split}) {
        const auto snap = e->snapshot();
        ASSERT_EQ(snap.images.size(), 1u);
        EXPECT_EQ(e->image(snap.images[0].image)->data, file);
        EXPECT_EQ(snap.row_text(0), "  done");
    }
    EXPECT_EQ(whole.take_pty_input(), "\x1b_Gi=5;OK\x1b\\") << "one answer for all pieces";
}

TEST(TerminalImage, AnUploadGivenUpDoesNotSwallowTheNext) {
    VtEngine e(options());
    e.feed(command("a=t,f=100,i=5,m=1", png(20, 20)) + show("i=6", 10, 10));
    EXPECT_EQ(e.take_pty_input(), "\x1b_Gi=6;OK\x1b\\");
    EXPECT_EQ(boxes(e), (Boxes{{0, 0, 1, 1}}));
}

TEST(TerminalImage, RawPixelsPlainAndCompressed) {
    VtEngine e(options());
    const auto data_of = [&](const std::string& sent) -> std::string {
        e.feed("\x1b[H" + command("a=d,d=A") + sent);
        const auto snap = e.snapshot();
        return snap.images.empty() ? "" : e.image(snap.images[0].image)->data;
    };
    const auto raw_command = [](const std::string& keys, const std::string& encoded) {
        return "\x1b_G" + keys + ";" + encoded + "\x1b\\";
    };
    const std::string small("\1\2\3\1\2\3\1\2\3\1\2\3", 12);
    EXPECT_EQ(data_of(command("a=T,f=24,s=2,v=2", small)), small);
    EXPECT_EQ(data_of(command("a=T,s=1,v=3", small)), small) << "RGBA unless it says otherwise";
    EXPECT_EQ(data_of(raw_command("a=T,f=24,s=2,v=2,o=z", "eNpjZGJmhCEAAKAAGQ==")), small);
    EXPECT_EQ(data_of(raw_command("a=T,f=24,s=2,v=2,o=z", "eAEBDADz/wECAwECAwECAwECAwCgABk=")), small);

    std::string noise;
    std::uint32_t v = 1;
    for (int i = 0; i < 20 * 20 * 3; ++i) {
        static constexpr unsigned char kValues[] = {0, 0, 0, 0, 80, 80, 160, 240};
        v = v * 1103515245u + 12345u;
        noise.push_back(static_cast<char>(kValues[(v >> 16) & 7u]));
    }
    static const std::string kNoise =
        "eNpFVIGBAzEIyoiMyIiMcAIm1+s3/WgQ0JQ8eYEQcDQPeSRR3j2HXQDMHpo7uw47iw75CDhRUMGTk/pceM331goK"
        "vHAAJhSIKZ9d5bS2pj+nFpsWJHXVVpnFZcpki/gtgdiEpTEkRkRIOQ2XUfQs8J4JGCyRlaIe59MllON6Ip2w9eKz"
        "LLHCc2Cjh5c6aw1uNcYCPjmJsVKS7+U5MI1AOSw3umuuo9I+eD04K56lUH3RqhsanLQ+afYtofU5RvHXUpe5JaB8"
        "pZ1lBCIfqz49QPbI+mKjZsps38nILWgtyNSFZYAVrh6ePNi+lc34UJrrSwXeoVv6+c8Rrt1nJxELWOBxVIVtW9v1"
        "4uFV23kxU8XSc9F3GlpV6CzgBu0vykvNG4W9WLpj0QbIs6Cr6J/PFu1gMR3hu4rPgAwv9S5Tgq6ka23m5HUV7zrp"
        "XpWQZ2VgITurz5F7C9UttzgCw6v9ZCVfJ/23HnoSOhOqZDzh9qlTtL88KOGc7y8AcD6qtUqw";
    EXPECT_EQ(data_of(raw_command("a=T,f=24,s=20,v=20,o=z", kNoise)), noise);

    // Damaged, cut short, and more than the size it gave.
    e.take_pty_input();
    std::string damaged = kNoise;
    damaged[200] = damaged[200] == 'A' ? 'B' : 'A';
    for (const auto& [keys, encoded] : std::vector<std::pair<std::string, std::string>>{
             {"a=T,i=9,f=24,s=20,v=20,o=z", damaged},
             {"a=T,i=9,f=24,s=20,v=20,o=z", kNoise.substr(0, 200)},
             {"a=T,i=9,f=24,s=2,v=2,o=z", kNoise},
             {"a=T,i=9,f=24,s=2,v=2,o=z", "AAAA"}}) {
        EXPECT_EQ(data_of(raw_command(keys, encoded)), "");
        EXPECT_EQ(e.take_pty_input(), "\x1b_Gi=9;EINVAL: decompression failed\x1b\\");
    }
}

TEST(TerminalImage, WhatIsWrongIsSaidUnlessAskedNotTo) {
    VtEngine e(options());
    const auto reply = [&](const std::string& sent) {
        e.feed(sent);
        return e.take_pty_input();
    };
    const auto says = [](const std::string& message) { return "\x1b_Gi=1;" + message + "\x1b\\"; };
    EXPECT_EQ(reply(command("i=1,f=24,s=2,v=2", "abc")), says("ENODATA: insufficient image data"));
    EXPECT_EQ(reply(command("i=1,f=24", "abc")), says("EINVAL: dimensions required"));
    EXPECT_EQ(reply(command("i=1,f=24,s=20000,v=2", "abc")), says("EINVAL: dimensions too large"));
    EXPECT_EQ(reply(command("i=1,f=100", png(9000, 9000))), says("EINVAL: dimensions too large"));
    EXPECT_EQ(reply(command("i=1,f=100", png(0, 5))), says("EINVAL: dimensions too large"));
    EXPECT_EQ(reply(command("i=1,f=100", "GIF89a, not a PNG file, but long enough to be one")),
              says("EBADPNG: not a PNG image"));
    EXPECT_EQ(reply(command("i=1,f=99", "abc")), says("EINVAL: unsupported format"));
    EXPECT_EQ(reply(command("i=1,o=x,f=100", png(1, 1))), says("EINVAL: unsupported compression"));
    EXPECT_EQ(reply(command("i=1,t=s,f=100", "name")), says("EINVAL: unsupported medium"));
    EXPECT_EQ(reply(command("i=1,t=f,f=100", "/a.png")), says("EINVAL: unsupported medium"))
        << "nobody reads files for this engine";
    EXPECT_EQ(reply("\x1b_Gi=1,f=24,s=1,v=1;a*b=\x1b\\"), says("EINVAL: invalid base64"));
    EXPECT_EQ(reply(command("i=1,a=f", "abc")), says("EINVAL: unsupported action"));
    EXPECT_EQ(reply(command("i=1,I=2,f=100", png(1, 1))),
              "\x1b_Gi=1,I=2;EINVAL: both an image id and a number\x1b\\");
    EXPECT_EQ(reply(command("i=1,a=p,P=4")), says("EINVAL: relative placements are not supported"));
    EXPECT_EQ(reply(command("i=1,f=24,q=1", "abc")), says("EINVAL: dimensions required"));
    EXPECT_EQ(reply(command("i=1,f=24,q=2", "abc")), "");
    EXPECT_EQ(reply(command("i=1,f=100,q=1", png(1, 1))), "");
    EXPECT_EQ(reply(command("f=100", png(1, 1))), "") << "no id: nobody to answer";
    EXPECT_EQ(reply(command("a=T,p=3,i=1,f=100", png(1, 1))), "\x1b_Gi=1,p=3;OK\x1b\\");
    // Not commands at all, and one cut off by another sequence.
    EXPECT_EQ(reply("\x1b_Hello\x1b\\\x1b_G\x1b\\\x1b_Gi\x1b\\\x1b_Gi=-4;\x1b\\\x1b_Gi=1,a=p\x1b[m"), "");
}

TEST(TerminalImage, AnImageNumberGetsAnId) {
    VtEngine e(options());
    e.feed(command("I=13,f=100", png(10, 20)));
    const std::string reply = e.take_pty_input();
    ASSERT_TRUE(reply.starts_with("\x1b_Gi=")) << reply;
    ASSERT_TRUE(reply.ends_with(",I=13;OK\x1b\\")) << reply;
    const std::string id = reply.substr(5, reply.find(',') - 5);
    e.feed(command("a=p,I=13,C=1") + command("a=p,i=" + id));
    EXPECT_EQ(e.take_pty_input(), "\x1b_Gi=" + id + ",I=13;OK\x1b\\" + "\x1b_Gi=" + id + ";OK\x1b\\");
    EXPECT_EQ(e.snapshot().images.size(), 2u);
}

TEST(TerminalImage, FilesAreReadByTheHostOnly) {
    std::vector<ImageFileRequest> asked;
    EngineEvents events;
    events.read_image_file = [&](const ImageFileRequest& r) -> std::optional<std::string> {
        asked.push_back(r);
        return r.path == "/there.png" ? std::optional(png(10, 20)) : std::nullopt;
    };
    VtEngine e(options(), events);
    e.feed(command("a=T,i=1,t=f,f=100", "/there.png") + command("a=T,i=2,t=t,f=100,S=99,O=7", "/gone.png"));
    EXPECT_EQ(e.take_pty_input(), "\x1b_Gi=1;OK\x1b\\\x1b_Gi=2;EBADF: cannot read the file\x1b\\");
    ASSERT_EQ(asked.size(), 2u);
    EXPECT_FALSE(asked[0].temporary);
    EXPECT_TRUE(asked[1].temporary);
    EXPECT_EQ(asked[1].size, 99u);
    EXPECT_EQ(asked[1].offset, 7u);
    e.feed(command("a=T,i=3,t=f,f=100", std::string("/a\0b", 4)) + command("a=T,i=3,t=f,f=100"));
    EXPECT_EQ(asked.size(), 2u) << "no path";
}

TEST(TerminalImage, ItScrollsIntoTheHistoryAndGoesWithIt) {
    VtEngine e(options());
    e.feed("\x1b[9;1H" + show("i=1,C=1", 20, 40));
    EXPECT_EQ(boxes(e), (Boxes{{8, 0, 2, 2}}));
    e.feed("\x1b[10;1H\n\n\n");
    EXPECT_EQ(boxes(e), (Boxes{{5, 0, 2, 2}}));
    e.feed("\n\n\n\n\n\n");
    EXPECT_EQ(boxes(e), (Boxes{{-1, 0, 2, 2}})) << "half of it is in the history";
    e.feed("\n\n");
    EXPECT_EQ(boxes(e), (Boxes{{-3, 0, 2, 2}}));
    e.feed("\x1b[2J");
    EXPECT_EQ(boxes(e), (Boxes{{-3, 0, 2, 2}})) << "clearing the screen leaves the history";
    e.feed("\x1b[3J");
    EXPECT_TRUE(boxes(e).empty());
}

TEST(TerminalImage, ItIsForgottenWithTheOldestLines) {
    VtEngineOptions o = options();
    o.history.max_lines = 5;
    VtEngine e(o);
    e.feed(show("i=1,C=1", 20, 40) + "\x1b[10;1H" + std::string(6, '\n'));
    EXPECT_EQ(boxes(e), (Boxes{{-6, 0, 2, 2}})) << "its second line is still there";
    e.feed("\n");
    EXPECT_TRUE(boxes(e).empty());
}

TEST(TerminalImage, ClearingTheScreenFreesWhatItShowed) {
    VtEngine e(options());
    e.feed(show("i=1", 20, 40) + "\x1b[2J");
    EXPECT_TRUE(boxes(e).empty());
    e.take_pty_input();
    e.feed(command("a=p,i=1"));
    EXPECT_EQ(e.take_pty_input(), "\x1b_Gi=1;ENOENT: image not found\x1b\\");
    e.feed(show("i=1", 20, 40) +
           "\x1b"
           "c");
    EXPECT_TRUE(boxes(e).empty()) << "a reset clears too";
}

TEST(TerminalImage, TheAlternateScreenHasItsOwnImages) {
    VtEngine e(options());
    e.feed(show("i=1", 20, 40) + "\x1b[?1049h");
    EXPECT_TRUE(boxes(e).empty());
    e.feed("\x1b[H" + show("i=1", 10, 20));
    EXPECT_EQ(boxes(e), (Boxes{{0, 0, 1, 1}}));
    e.feed("\x1b[?1049l");
    EXPECT_EQ(boxes(e), (Boxes{{0, 0, 2, 2}}));
    e.feed("\x1b[?1049h");
    EXPECT_TRUE(boxes(e).empty()) << "the alternate screen starts empty";
}

TEST(TerminalImage, OnTheAlternateScreenItScrollsOutAtTheTop) {
    VtEngine e(options());
    e.feed("\x1b[?1049h\x1b[2;1H" + show("i=1,C=1", 20, 40) + "\x1b[10;1H\n\n");
    EXPECT_EQ(boxes(e), (Boxes{{-1, 0, 2, 2}}));
    e.feed("\n");
    EXPECT_TRUE(boxes(e).empty());
}

TEST(TerminalImage, InAScrollRegionItIsCutOffAtTheEdge) {
    VtEngine e(options());
    // Below the region and inside it; the region starts at the top, so its lines go to the history.
    e.feed("\x1b[9;1H" + show("i=1,C=1", 20, 40) + "\x1b[2;1H" + show("i=2,C=1", 20, 40));
    e.feed("\x1b[1;6r\x1b[6;1H\n");
    EXPECT_EQ(boxes(e), (Boxes{{8, 0, 2, 2}, {0, 0, 2, 2}}));
    e.feed("\x1b[r" + command("a=d,d=A"));

    // A region with a fixed line above it.
    e.feed("\x1b[3;1H" + show("i=3,C=1", 20, 60) + "\x1b[2;6r\x1b[6;1H\n\n");
    auto images = e.snapshot().images;
    ASSERT_EQ(images.size(), 1u);
    EXPECT_EQ(box(images[0]), (Box{1, 0, 2, 2}));
    EXPECT_EQ(images[0].y, -20) << "its first row is cut off";
    EXPECT_EQ(images[0].height, 60);
    e.feed("\x1b[2;1H\x1bM\x1bM\x1bM\x1bM");
    images = e.snapshot().images;
    ASSERT_EQ(images.size(), 1u);
    EXPECT_EQ(box(images[0]), (Box{5, 0, 1, 2})) << "and stays so on the way back down";
    e.feed("\x1bM");
    EXPECT_TRUE(boxes(e).empty());
}

TEST(TerminalImage, ALowerScreenAndBack) {
    VtEngine e(options());
    e.feed("\x1b[8;1H" + show("i=1,C=1", 20, 40) + "\x1b[10;1Hlast");
    e.resize(6, 40);
    EXPECT_EQ(e.snapshot().row_text(5), "last");
    EXPECT_EQ(boxes(e), (Boxes{{3, 0, 2, 2}}));
    e.resize(10, 40);
    EXPECT_EQ(e.snapshot().row_text(9), "last");
    EXPECT_EQ(boxes(e), (Boxes{{7, 0, 2, 2}}));
}

TEST(TerminalImage, NewDataForAnIdReplacesTheOld) {
    VtEngine e(options());
    e.feed(show("i=1,C=1", 20, 40));
    const auto before = e.snapshot().images[0].image;
    e.feed(show("i=1,C=1", 20, 40));
    ASSERT_EQ(e.snapshot().images.size(), 1u);
    EXPECT_NE(e.snapshot().images[0].image, before) << "a window must not keep drawing the old one";
    // A named placement moves; one without a name is one more.
    e.feed("\x1b[5;5H" + command("a=p,i=1,p=2,C=1") + "\x1b[6;6H" + command("a=p,i=1,p=2,C=1"));
    EXPECT_EQ(boxes(e), (Boxes{{0, 0, 2, 2}, {5, 5, 2, 2}}));
}

TEST(TerminalImage, Deleting) {
    const std::string setup = "\x1b[1;1H" + show("i=1,C=1,z=1", 20, 40) + "\x1b[1;11H" +
                              command("a=p,i=1,p=5,C=1,z=2") + "\x1b[5;1H" + show("i=2,C=1,z=3", 20, 40);
    const Box a{0, 0, 2, 2}, b{0, 10, 2, 2}, c{4, 0, 2, 2};
    const auto after = [&](const std::string& keys) {
        VtEngine e(options());
        e.feed(setup + "\x1b[2;2H" + command("a=d" + keys));
        return boxes(e);
    };
    EXPECT_EQ(after(""), Boxes{});
    EXPECT_EQ(after(",d=i,i=1"), (Boxes{c}));
    EXPECT_EQ(after(",d=i,i=1,p=5"), (Boxes{a, c}));
    EXPECT_EQ(after(",d=i,i=9"), (Boxes{a, b, c}));
    EXPECT_EQ(after(",d=c"), (Boxes{b, c}));
    EXPECT_EQ(after(",d=p,x=12,y=1"), (Boxes{a, c}));
    EXPECT_EQ(after(",d=p"), (Boxes{a, b, c}));
    EXPECT_EQ(after(",d=q,x=12,y=1,z=1"), (Boxes{a, b, c}));
    EXPECT_EQ(after(",d=q,x=12,y=1,z=2"), (Boxes{a, c}));
    EXPECT_EQ(after(",d=x,x=1"), (Boxes{b}));
    EXPECT_EQ(after(",d=y,y=6"), (Boxes{a, b}));
    EXPECT_EQ(after(",d=z,z=3"), (Boxes{a, b}));
    EXPECT_EQ(after(",d=r,x=2,y=7"), (Boxes{a, b}));
    EXPECT_EQ(after(",d=f,i=1"), (Boxes{a, b, c}));

    // Lower case keeps the data, upper case frees it once nothing shows it.
    for (const auto& [keys, kept] : std::vector<std::pair<std::string, bool>>{{"d=i,i=1", true},
                                                                              {"d=I,i=1", false},
                                                                              {"d=I,i=1,p=5", true},
                                                                              {"d=a", true},
                                                                              {"d=A", false},
                                                                              {"d=R,x=1,y=1", false}}) {
        VtEngine e(options());
        e.feed(setup + command("a=d," + keys));
        e.take_pty_input();
        e.feed(command("a=p,i=1"));
        EXPECT_EQ(e.take_pty_input().find("OK") != std::string::npos, kept) << keys;
    }
}

TEST(TerminalImage, OrderIsByZThenId) {
    VtEngine e(options());
    e.feed(show("i=9,C=1", 10, 20) + show("i=3,C=1", 20, 20) + show("i=4,C=1,z=-5", 30, 20));
    EXPECT_EQ(boxes(e), (Boxes{{0, 0, 1, 3}, {0, 0, 1, 2}, {0, 0, 1, 1}}));
    EXPECT_EQ(e.snapshot().images[0].z, -5);
}

TEST(TerminalImage, PlaceholderCellsShowTheirPart) {
    VtEngine e(options());
    // A 40 x 40 image in a grid of 4 x 2 cells (40 x 40 pixels): it fits exactly.
    e.feed(command("a=T,U=1,f=100,i=42,c=4,r=2,q=2", png(40, 40)));
    EXPECT_TRUE(boxes(e).empty()) << "nothing asks for it yet";
    EXPECT_EQ(e.snapshot().cursor.col, 0);
    const std::string first =
        placeholder({0x0305, 0x0305}) + placeholder({}) + placeholder({}) + placeholder({});
    const std::string second =
        placeholder({0x030D}) + placeholder({0x030D, 0x030D}) + placeholder({0x030D}) + placeholder({});
    e.feed("\x1b[38;5;42m\x1b[3;6H" + first + "\x1b[4;6H" + second + "\x1b[m");
    auto images = e.snapshot().images;
    ASSERT_EQ(images.size(), 1u) << "both rows are one drawing";
    EXPECT_EQ(box(images[0]), (Box{2, 5, 2, 4}));
    EXPECT_EQ(images[0].x, 0);
    EXPECT_EQ(images[0].y, 0);
    EXPECT_EQ(images[0].width, 40);
    EXPECT_EQ(images[0].height, 40);
    EXPECT_EQ(e.snapshot().row_text(2), "") << "they are no text";

    // Text over a slot: what is left shows, still in its place.
    e.feed("\x1b[38;5;42m\x1b[3;8H" + placeholder({0x0305, 0x030E}) + "\x1b[m\x1b[3;7Hx");
    images = e.snapshot().images;
    ASSERT_EQ(images.size(), 3u);
    EXPECT_EQ(box(images[1]), (Box{2, 7, 1, 2}));
    EXPECT_EQ(images[1].x, -20);
    EXPECT_EQ(box(images[2]), (Box{3, 5, 1, 4}));
    EXPECT_EQ(images[2].y, -20);
}

TEST(TerminalImage, PlaceholderIdsInFullColourAndWideImages) {
    VtEngine e(options());
    // Id 0x02010203: the low bytes are the colour, the high one is the third mark. The image keeps
    // its shape and is centred in its 38 x 2 cells.
    e.feed(command("a=T,U=1,f=100,i=33620483,c=38,r=2", png(40, 40)));
    EXPECT_EQ(e.take_pty_input(), "\x1b_Gi=33620483;OK\x1b\\");
    std::string row = "\x1b[38;2;1;2;3m";
    // Column 34's mark, U+0487, is one of those libvterm's own table of combining characters lacks.
    for (const char32_t col : {0x0486, 0x0487, 0x0592})
        row += placeholder({0x0305, static_cast<char32_t>(col), 0x030E});
    e.feed(row + "\x1b[m|");
    const auto snap = e.snapshot();
    EXPECT_EQ(snap.at(0, 3).chars[0], U'|') << "marks take no cells";
    ASSERT_EQ(snap.images.size(), 1u);
    EXPECT_EQ(box(snap.images[0]), (Box{0, 0, 1, 3}));
    EXPECT_EQ(snap.images[0].width, 40);
    EXPECT_EQ(snap.images[0].x, 170 - 330) << "column 33 of the grid is the first cell";
}

TEST(TerminalImage, PlaceholderCellsStayInTheHistory) {
    VtEngine e(options());
    e.feed(command("a=T,U=1,f=100,i=42,c=2,r=2,q=2", png(40, 40)) + "\x1b[38;5;42m" +
           placeholder({0x0305, 0x0305}) + placeholder({}) + "\r\n" + placeholder({0x030D, 0x0305}) +
           placeholder({}) + "\x1b[m\x1b[10;1H\n");
    EXPECT_EQ(boxes(e), (Boxes{{-1, 0, 2, 2}})) << "half in the history, half on the screen";
    e.feed("\n\n");
    const auto images = e.snapshot().images;
    ASSERT_EQ(images.size(), 1u);
    EXPECT_EQ(box(images[0]), (Box{-3, 0, 2, 2}));
    e.resize(13, 40);
    EXPECT_EQ(boxes(e), (Boxes{{0, 0, 2, 2}})) << "back on the screen the cells show it again, once";
}

TEST(TerminalImage, TheOldestGoWhenThereAreTooMany) {
    VtEngine e(options());
    // 8 MiB each: eight fit.
    const std::string pixels(1024 * 2048 * 4, 'p');
    for (int i = 1; i <= 9; ++i)
        e.feed(command("i=" + std::to_string(i) + ",s=1024,v=2048,a=" + (i == 1 ? "T,C=1" : "t"), pixels));
    static_assert(kMaxImagesBytes == 64u * 1024u * 1024u);
    e.take_pty_input();
    const auto there = [&](int i) {
        e.feed(command("a=p,C=1,p=1,i=" + std::to_string(i)));
        return e.take_pty_input().find("OK") != std::string::npos;
    };
    EXPECT_TRUE(there(1)) << "it is on the screen";
    EXPECT_FALSE(there(2));
    EXPECT_TRUE(there(3));
    EXPECT_TRUE(there(9));
}

TEST(TerminalImage, AHandoverKeepsImagesAndAHalfDoneUpload) {
    VtEngine a(options());
    const std::string file = png(20, 40);
    a.feed(show("i=1,C=1", 20, 40) + "\x1b[10;1H\n\n" + command("a=T,U=1,f=100,i=2,c=2,r=1", file));
    a.resize(10, 40, 9, 18);
    a.feed("\x1b_Ga=T,f=100,i=3,m=1;" + base64_encode(file).substr(0, 20) + "\x1b\\");
    const std::string state = a.save_state();
    ASSERT_FALSE(state.empty());
    const auto b = VtEngine::restore(options(), {}, state);
    for (VtEngine* e : {&a, b.get()}) {
        e->take_pty_input();
        e->feed("\x1b_Gm=0;" + base64_encode(file).substr(20) + "\x1b\\\x1b[38;5;2m" + placeholder({0x0305}));
        EXPECT_EQ(e->take_pty_input(), "\x1b_Gi=3;OK\x1b\\");
    }
    EXPECT_EQ(a.snapshot().images.size(), 3u);
    EXPECT_EQ(a.snapshot().images, b->snapshot().images);
    EXPECT_EQ(b->snapshot().cell_width, 9);
    for (const auto& p : b->snapshot().images)
        EXPECT_EQ(b->image(p.image)->data, file);
}

TEST(TerminalImage, AStateFromBeforeImagesIsRead) {
    VtEngine a(options());
    a.feed("before");
    std::string state = a.save_state();
    // Format 2 is format 1, the size of a cell and an engine's images, before the closing mark.
    constexpr std::size_t kAdded = 4 + 4 + 2 * (8 + 8) + 1 + 8 + 4 + 1;
    state.erase(state.size() - 4 - kAdded, kAdded);
    state[4] = 1;
    const auto b = VtEngine::restore(options(), {}, state);
    EXPECT_EQ(b->snapshot().row_text(0), "before");
    b->feed("\r\n" + show("i=1", 20, 40));
    EXPECT_EQ(boxes(*b), (Boxes{{1, 0, 2, 2}}));
    state[4] = 3;
    EXPECT_THROW(VtEngine::restore(options(), {}, state), std::runtime_error);
}

// Whatever a program sends, the placements a window gets are ones it can draw.
TEST(TerminalImage, AnyOrderOfCommandsAndScrolling) {
    std::mt19937 rng(20261231);
    const auto pick = [&](int n) { return static_cast<int>(rng() % static_cast<unsigned>(n)); };
    for (int round = 0; round < 60; ++round) {
        VtEngineOptions o = options();
        o.history.max_lines = 20;
        VtEngine e(o);
        for (int step = 0; step < 150; ++step) {
            const auto number = [&](int n) { return std::to_string(pick(n)); };
            switch (pick(14)) {
                case 0:
                case 1:
                    e.feed(show("i=" + number(4) + ",c=" + number(9) + ",r=" + number(6) + ",X=" +
                                    number(30) + ",C=" + number(2) + ",U=" + number(2) + ",p=" + number(3),
                                static_cast<std::uint32_t>(1 + pick(300)),
                                static_cast<std::uint32_t>(1 + pick(300))));
                    break;
                case 2:
                    e.feed(command("a=p,i=" + number(4) + ",x=" + number(300) + ",h=" + number(300) +
                                   ",r=" + (pick(9) == 0 ? "4294967295" : number(4))));
                    break;
                case 3: {
                    static constexpr std::string_view kWhat = "aAiIcCpPqQrRxXyYzZ";
                    e.feed(command(std::string("a=d,d=") + kWhat[static_cast<std::size_t>(pick(18))] +
                                   ",i=" + number(4) + ",x=" + number(12) + ",y=" + number(12)));
                    break;
                }
                case 4:
                    e.feed("\x1b[" + number(12) + ";" + number(42) + "H");
                    break;
                case 5:
                    e.feed("\x1b[" + number(12) + ";" + number(12) + "r");
                    break;
                case 6:
                    e.feed(std::string(static_cast<std::size_t>(pick(12)), '\n'));
                    break;
                case 7:
                    e.feed("\x1bM\x1b[" + number(4) + "L\x1b[" + number(4) + "M");
                    break;
                case 8:
                    e.feed("\x1b[" + number(4) + "S\x1b[" + number(4) + "T");
                    break;
                case 9:
                    e.feed("\x1b[38;5;" + number(4) + "m" + placeholder({0x0305, 0x030D}) + placeholder({}));
                    break;
                case 10:
                    e.resize(3 + pick(12), 20 + pick(30), 5 + pick(10), 10 + pick(20));
                    break;
                case 11:
                    if (pick(3) == 0)
                        e.feed(pick(2) == 0 ? "\x1b[?1049h" : "\x1b[?1049l");
                    break;
                case 12:
                    if (pick(3) == 0)
                        e.feed("\x1b[" + number(4) + "J");
                    break;
                default:
                    e.feed("text ");
                    break;
            }
            const auto snap = e.snapshot();
            for (const ImagePlacement& p : snap.images) {
                const auto image = e.image(p.image);
                ASSERT_NE(image, nullptr);
                ASSERT_GT(p.rows, 0);
                ASSERT_GT(p.cols, 0);
                ASSERT_GT(p.width, 0);
                ASSERT_GT(p.height, 0);
                ASSERT_LT(p.row, snap.rows);
                ASSERT_GT(p.row + p.rows, -static_cast<int>(e.history().size()) - 1);
                ASSERT_GE(p.src_x, 0);
                ASSERT_GT(p.src_width, 0);
                ASSERT_LE(p.src_x + p.src_width, image->width);
                ASSERT_GT(p.src_height, 0);
                ASSERT_LE(p.src_y + p.src_height, image->height);
            }
            if (step % 50 == 49) {
                const auto copy = VtEngine::restore(o, {}, e.save_state());
                ASSERT_EQ(copy->snapshot().images, snap.images);
            }
        }
    }
}
