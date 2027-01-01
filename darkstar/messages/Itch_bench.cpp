// Dispatch and filtering over 2 GiB of the replayed day, each against a walk of the same messages,
// and dispatch of its first messages out of MoldUDP64 packets
#include "darkstar/messages/Itch.h"
#include "darkstar/messages/MoldUdp64.h"
#include "darkstar/testkit/Bench.h"
#include "darkstar/testkit/Stopwatch.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

using namespace darkstar::messages;
using namespace darkstar::messages::itch;
using namespace darkstar::testkit;

// Message 196,173,030 starts here, 6 GB into the day during regular trading hours
constexpr std::size_t slice_start = 6'000'000'003;
constexpr std::size_t slice_bytes = std::size_t{1} << 31;
constexpr std::size_t longest = 2 + 65'535;
constexpr std::size_t window = 1'000'000;  // messages a sample

std::size_t length_at(std::span<const std::byte> bytes, std::size_t at) {
    return (std::to_integer<std::size_t>(bytes[at]) << 8) |
           std::to_integer<std::size_t>(bytes[at + 1]);
}

[[noreturn]] void fail(const char* what) {
    std::fprintf(stderr, "%s\n", what);
    std::abort();
}

// Each ITCH type's length by its type byte, to check the slice starts and stays on messages
template <class... Message>
consteval std::array<std::size_t, 256> lengths() {
    std::array<std::size_t, 256> out{};
    ((out[static_cast<unsigned char>(Message::type)] = Message::bytes), ...);
    return out;
}

constexpr auto length_of =
    lengths<SystemEvent, StockDirectory, StockTradingAction, RegShoRestriction,
            MarketParticipantPosition, MwcbDeclineLevel, MwcbStatus, IpoQuotingPeriodUpdate,
            LuldAuctionCollar, OperationalHalt, AddOrder, AddOrderMpid, OrderExecuted,
            OrderExecutedWithPrice, OrderCancel, OrderDelete, OrderReplace, Trade, CrossTrade,
            BrokenTrade, NetOrderImbalance, RetailPriceImprovement, DirectListingPriceDiscovery>();

// The slice's whole messages, mapped read only and paged in once per process
std::span<const std::byte> slice() {
    static const std::span<const std::byte> bytes = [] {
        const std::string path = std::string(DARKSTAR_DATA_DIR) + "/itch/01302020.NASDAQ_ITCH50";
        const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            fail("no day file to benchmark on");
        }
        const std::size_t page = static_cast<std::size_t>(sysconf(_SC_PAGESIZE));
        const std::size_t from = slice_start / page * page;
        const std::size_t mapped = slice_start - from + slice_bytes + longest;
        struct stat file{};
        if (fstat(fd, &file) != 0 || static_cast<std::size_t>(file.st_size) < from + mapped) {
            fail("the day file is too short for the slice");
        }
        void* map = mmap(nullptr, mapped, PROT_READ, MAP_PRIVATE | MAP_POPULATE, fd,
                         static_cast<off_t>(from));
        close(fd);
        if (map == MAP_FAILED) {
            fail("could not map the day file");
        }
        const auto* first = static_cast<const std::byte*>(map) + (slice_start - from);
        const std::span<const std::byte> all(first, slice_bytes + longest);
        std::size_t at = 0;
        while (at < slice_bytes) {
            const std::size_t length = length_at(all, at);
            if (length == 0 || length != length_of[std::to_integer<unsigned char>(all[at + 2])]) {
                fail("the slice is not on whole ITCH messages");
            }
            at += 2 + length;
        }
        return all.first(at);
    }();
    return bytes;
}

volatile std::uint64_t sink = 0;

// Times windows of the slice in turn, starting again from its beginning when it runs out
template <class Visit>
void time_windows(std::span<double> samples, Visit visit) {
    const std::span<const std::byte> bytes = slice();
    std::size_t at = 0;
    for (double& sample : samples) {
        if (at >= bytes.size()) {
            at = 0;
        }
        std::size_t messages = 0;
        const std::uint64_t start = ticks_start();
        while (messages < window && at < bytes.size()) {
            const std::size_t length = length_at(bytes, at);
            visit(bytes.subspan(at + 2, length));
            at += 2 + length;
            ++messages;
        }
        sample = ticks_to_ns(ticks_stop() - start) / static_cast<double>(messages);
    }
}

// Reads what a book builder needs from each type that changes the book
struct Book {
    std::uint64_t sum = 0;
    void on(const AddOrder& m) {
        sum += m.ref + m.shares + static_cast<std::uint64_t>(m.price.value) + m.locate +
               static_cast<unsigned char>(m.side);
    }
    void on(const AddOrderMpid& m) {
        sum += m.ref + m.shares + static_cast<std::uint64_t>(m.price.value) + m.locate +
               static_cast<unsigned char>(m.side);
    }
    void on(const OrderExecuted& m) { sum += m.ref + m.executed_shares + m.locate; }
    void on(const OrderExecutedWithPrice& m) {
        sum += m.ref + m.executed_shares + static_cast<std::uint64_t>(m.execution_price.value) +
               m.locate;
    }
    void on(const OrderCancel& m) { sum += m.ref + m.cancelled_shares + m.locate; }
    void on(const OrderDelete& m) { sum += m.ref + m.locate; }
    void on(const OrderReplace& m) {
        sum += m.old_ref + m.new_ref + m.shares + static_cast<std::uint64_t>(m.price.value) +
               m.locate;
    }
};

// The slice was checked whole so any message dispatch refuses means dispatch is wrong
void check_dispatched(std::uint64_t refused) {
    if (refused != 0) {
        fail("dispatch refused a message the slice check accepted");
    }
}

void dispatch_book(std::span<double> samples) {
    Book book;
    std::uint64_t refused = 0;
    time_windows(samples, [&](std::span<const std::byte> message) {
        const Dispatch result = dispatch_itch(message, book);
        refused += result == Dispatch::bad_size || result == Dispatch::unknown_type ? 1 : 0;
    });
    check_dispatched(refused);
    sink = book.sum;
}

// A thread's filter: the book changing messages of the stocks it owns, here every eighth locate
struct Filter {
    std::array<bool, 65'536> owned{};
    std::array<bool, 256> book{};
    Filter() {
        for (std::size_t locate = 0; locate < owned.size(); locate += 8) {
            owned[locate] = true;
        }
        for (const ItchType type :
             {ItchType::add_order, ItchType::add_order_mpid, ItchType::order_executed,
              ItchType::order_executed_with_price, ItchType::order_cancel, ItchType::order_delete,
              ItchType::order_replace}) {
            book[static_cast<unsigned char>(type)] = true;
        }
    }
};

bool keeps(const Filter& filter, std::span<const std::byte> message) {
    const ItchView view(message);
    const auto type = static_cast<unsigned char>(view.type().value_or(ItchType{}));
    const std::uint16_t locate = view.locate().value_or(0);
    // Both tables read every time, leaving the only branch to the caller
    return (static_cast<unsigned>(filter.owned[locate]) &
            static_cast<unsigned>(filter.book[type])) != 0;
}

// The lookup alone, without the branch a thread then takes on its answer
void view_filter(std::span<double> samples) {
    static const Filter filter;
    std::uint64_t kept = 0;
    time_windows(samples, [&](std::span<const std::byte> message) {
        kept += keeps(filter, message) ? 1 : 0;
    });
    sink = kept;
}

// A thread's whole path: look up, then decode only what it keeps
void filter_dispatch(std::span<double> samples) {
    static const Filter filter;
    Book book;
    std::uint64_t refused = 0;
    time_windows(samples, [&](std::span<const std::byte> message) {
        if (keeps(filter, message)) {
            const Dispatch result = dispatch_itch(message, book);
            refused += result == Dispatch::handled ? 0 : 1;
        }
    });
    check_dispatched(refused);
    sink = book.sum;
}

void bare_walk(std::span<double> samples) {
    std::uint64_t sum = 0;
    time_windows(samples, [&](std::span<const std::byte> message) {
        sum += std::to_integer<unsigned>(message[0]);
    });
    sink = sum;
}

constexpr std::size_t packet_bytes = 1'400;
constexpr std::size_t packet_count = 16'384;

// The slice's first messages in packets as full as the venue sends them
struct Packets {
    std::vector<std::span<const std::byte>> packets;
    std::size_t messages = 0;
    std::vector<std::byte> bytes = std::vector<std::byte>(packet_count * packet_bytes);

    Packets() {
        const std::span<const std::byte> source = slice();
        std::size_t at = 0;
        std::uint64_t next = 1;
        for (std::size_t i = 0; i < packet_count; ++i) {
            const auto buffer = std::span(bytes).subspan(i * packet_bytes, packet_bytes);
            mold::Packer packer(buffer, SessionName{}, next);
            while (packer.add(source.subspan(at + 2, length_at(source, at)))) {
                at += 2 + length_at(source, at);
            }
            next = packer.next_sequence();
            packets.push_back(packer.finish());
        }
        messages = static_cast<std::size_t>(next - 1);
    }
};

const Packets& all_packets() {
    static const Packets packets;
    return packets;
}

// Each sample is one pass over every packet, in ns a message
template <class Visit>
void time_packets(std::span<double> samples, Visit visit) {
    const Packets& all = all_packets();
    for (double& sample : samples) {
        const std::uint64_t start = ticks_start();
        for (const std::span<const std::byte> packet : all.packets) {
            visit(packet);
        }
        sample = ticks_to_ns(ticks_stop() - start) / static_cast<double>(all.messages);
    }
}

// A receiver's whole path through a packet: check it, walk it, and decode what changes the book
void packets_book(std::span<double> samples) {
    Book book;
    std::uint64_t refused = 0;
    time_packets(samples, [&](std::span<const std::byte> bytes) {
        const auto packet = mold::DownstreamPacket::read(bytes);
        if (!packet) {
            ++refused;
            return;
        }
        const mold::Walk walk =
            packet->for_each_message([&](std::uint64_t, std::span<const std::byte> message) {
                const Dispatch result = dispatch_itch(message, book);
                refused += result == Dispatch::bad_size || result == Dispatch::unknown_type ? 1 : 0;
            });
        refused += walk.whole ? 0 : 1;
    });
    check_dispatched(refused);
    sink = book.sum;
}

// The same blocks walked without a check, reading each message's first byte
void packets_walk(std::span<double> samples) {
    std::uint64_t sum = 0;
    time_packets(samples, [&](std::span<const std::byte> bytes) {
        for (std::size_t at = mold::header_bytes; at < bytes.size();) {
            sum += std::to_integer<unsigned>(bytes[at + 2]);
            at += 2 + length_at(bytes, at);
        }
    });
    sink = sum;
}

constexpr std::array benches{
    Bench{"dispatch_book", dispatch_book, bare_walk, 70},
    Bench{"view_filter", view_filter, bare_walk, 70},
    Bench{"filter_dispatch", filter_dispatch, bare_walk, 70},
    Bench{"packets_book", packets_book, packets_walk, 70},
};

}  // namespace

int main(int argc, char** argv) { return bench_main(argc, argv, benches); }
