#pragma once

#include "darkstar/messages/DayReader.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/venue/Slots.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace darkstar::venue {

// Reads the real day's messages one at a time
class DayFile {
public:
    explicit DayFile(platform::InputFile file) : file_(std::move(file)) {}

    static std::string path() {
        return std::string(DARKSTAR_DATA_DIR) + "/itch/01302020.NASDAQ_ITCH50";
    }

    // Nothing at the end of the file, or when it cannot be read
    std::optional<DaySlot> next() {
        for (;;) {
            if (const auto message = reader_->next()) {
                return day_slot(*message);
            }
            const auto got = file_.read(offset_, chunk_);
            if (!got || *got == 0) {
                whole_ = got && offset_ == file_.size() && reader_->pending() == 0;
                return std::nullopt;
            }
            offset_ += *got;
            reader_->give(std::span(chunk_).first(*got));
        }
    }
    // Whether the last next found the file's end and not an error or half a message
    [[nodiscard]] bool whole() const { return whole_; }

private:
    platform::InputFile file_;
    std::unique_ptr<messages::DayReader> reader_ = std::make_unique<messages::DayReader>();
    std::vector<std::byte> chunk_ = std::vector<std::byte>(std::size_t{1} << 20);
    std::uint64_t offset_ = 0;
    bool whole_ = false;
};

}  // namespace darkstar::venue
