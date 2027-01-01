// Which names of image files agent-host opens on macOS: files by their full path, never a device.
#include <gtest/gtest.h>

#include "../../../libs/host/src/host_os.hpp"

using agentdesk::host::detail::image_file_path;

TEST(ImageFileNames, OnlyFullPathsAndNoDevices) {
    EXPECT_TRUE(image_file_path("/usr/bin/true"));
    for (const char* name : {"usr/bin/true", "~/a.png", "/dev/null", "/dev/fd/0", "/usr/../dev/null", "/not/there"})
        EXPECT_FALSE(image_file_path(name)) << name;
}
