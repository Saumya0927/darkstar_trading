#pragma once

#include <string>
#include <string_view>

namespace darkstar::testkit {

// A fresh folder under /tmp, deleted with its contents on destruction. Aborts if it can't be made.
class ScratchDir {
public:
    explicit ScratchDir(std::string_view prefix);
    ScratchDir(const ScratchDir&) = delete;
    ScratchDir& operator=(const ScratchDir&) = delete;
    ~ScratchDir();

    const std::string& path() const noexcept { return path_; }
    std::string file(std::string_view name) const { return path_ + "/" + std::string(name); }

private:
    std::string path_;
};

}  // namespace darkstar::testkit
