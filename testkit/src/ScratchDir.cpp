#include "darkstar/testkit/ScratchDir.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace darkstar::testkit {

ScratchDir::ScratchDir(std::string_view prefix) : path_("/tmp/" + std::string(prefix) + "-XXXXXX") {
    if (mkdtemp(path_.data()) == nullptr) {
        std::fprintf(stderr, "cannot create a scratch folder %s\n", path_.c_str());
        std::abort();
    }
}

ScratchDir::~ScratchDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path_, ignored);
}

}  // namespace darkstar::testkit
