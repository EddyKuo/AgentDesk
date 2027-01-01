// Which names of image files Windows' agent-host opens: a drive's files, never a server or a device.
#include <gtest/gtest.h>

#include "../../../libs/host/src/host_os.hpp"

using agentdesk::host::detail::image_file_path;

TEST(ImageFileNames, OnlyFilesOnADrive) {
    EXPECT_EQ(image_file_path("C:\\pictures\\a.png"), L"C:\\pictures\\a.png");
    EXPECT_EQ(image_file_path("c:/pictures/x/../a.png"), L"c:\\pictures\\a.png");
    for (const char* name : {"\\\\server\\share\\a.png", "//server/share/a.png", "\\\\?\\C:\\a.png",
                             "\\\\?\\UNC\\server\\share\\a.png", "\\\\.\\pipe\\x", "C:a.png", "\\a.png", "C:",
                             "file:///C:/a.png", "NUL", "CON"})
        EXPECT_FALSE(image_file_path(name)) << name;
}
