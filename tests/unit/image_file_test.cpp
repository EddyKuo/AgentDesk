// Files a program asks its terminal to show: what the host reads, and what it deletes.
#include <filesystem>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "../../libs/host/src/image_file.hpp"

namespace fs = std::filesystem;
using agentdesk::host::read_image_file;
using agentdesk::terminal::ImageFileRequest;

namespace {

std::string utf8(const fs::path& p) {
    const auto s = p.u8string();
    return {reinterpret_cast<const char*>(s.data()), s.size()};
}

class ImageFile : public testing::Test {
protected:
    void SetUp() override {
        const auto* test = testing::UnitTest::GetInstance()->current_test_info();
        dir_ = fs::canonical(fs::temp_directory_path()) / (std::string("agentdesk-imagefile-") + test->name());
        fs::remove_all(dir_);
        fs::create_directories(dir_);
    }
    void TearDown() override {
        std::error_code ec;
        fs::remove_all(dir_, ec);
    }
    fs::path file(const fs::path& name, const std::string& bytes = "0123456789") const {
        const auto p = dir_ / name;
        fs::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary) << bytes;
        return p;
    }
    static ImageFileRequest ask(const fs::path& p) {
        ImageFileRequest r;
        r.path = utf8(p);
        return r;
    }
    fs::path dir_;
};

}  // namespace

TEST_F(ImageFile, AllOfItOrThePartAskedFor) {
    auto r = ask(file(u8"\u5716\u7247.png"));
    EXPECT_EQ(read_image_file(r), "0123456789");
    r.offset = 3;
    EXPECT_EQ(read_image_file(r), "3456789");
    r.size = 4;
    EXPECT_EQ(read_image_file(r), "3456");
    r.size = 400;
    EXPECT_EQ(read_image_file(r), "3456789");
    r.offset = 10;
    EXPECT_FALSE(read_image_file(r));
    r = ask(dir_ / "a.png");
    EXPECT_FALSE(read_image_file(r)) << "not there";
    r = ask(file("a.png"));
    r.max_bytes = 9;
    EXPECT_FALSE(read_image_file(r)) << "too large";
    r.size = 9;
    EXPECT_TRUE(read_image_file(r));
}

TEST_F(ImageFile, OnlyOrdinaryFilesOfThisComputer) {
    EXPECT_FALSE(read_image_file(ask(dir_))) << "a folder";
    for (const char* name : {"", "a.png", "../a.png", "C:\\\xFF\xFE.png", "/tmp/\xFF\xFE.png"}) {
        ImageFileRequest r;
        r.path = name;
        EXPECT_FALSE(read_image_file(r)) << name;
    }
}

TEST_F(ImageFile, DeletesOnlyATemporaryFileMadeForThis) {
    const auto made = file("tty-graphics-protocol-1.png");
    EXPECT_TRUE(read_image_file(ask(made)));
    EXPECT_TRUE(fs::exists(made)) << "it was not said to be temporary";
    auto r = ask(made);
    r.temporary = true;
    EXPECT_EQ(read_image_file(r), "0123456789");
    EXPECT_FALSE(fs::exists(made));

    const auto other = file("photo.png");
    r = ask(other);
    r.temporary = true;
    EXPECT_TRUE(read_image_file(r));
    EXPECT_TRUE(fs::exists(other)) << "no name of the protocol's";

    // The right name, but outside the folder for temporary files.
    const auto elsewhere = fs::canonical(fs::current_path()) / "tty-graphics-protocol-elsewhere.png";
    std::ofstream(elsewhere, std::ios::binary) << "x";
    r = ask(elsewhere);
    r.temporary = true;
    EXPECT_TRUE(read_image_file(r));
    EXPECT_TRUE(fs::exists(elsewhere));
    fs::remove(elsewhere);
}
