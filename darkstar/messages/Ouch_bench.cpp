// Putting an order into its packet and reading the venue's answers, each against a plain copy
#include "darkstar/messages/Ouch.h"
#include "darkstar/messages/Reassembler.h"
#include "darkstar/messages/SoupBinTcp.h"
#include "darkstar/testkit/Bench.h"
#include "darkstar/testkit/Stopwatch.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <type_traits>
#include <vector>

namespace {

using namespace darkstar::messages;
using namespace darkstar::testkit;

constexpr std::size_t count = 4'096;  // enough varied messages that no branch learns their order
constexpr std::size_t passes = 64;    // over all of them in each sample
// A buffer across two cache lines in some runs and not in others would make the runs disagree
constexpr std::size_t cache_line = 64;

[[noreturn]] void fail(const char* what) {
    std::fprintf(stderr, "%s\n", what);
    std::abort();
}

// The same numbers in every run give the subject and the control the same messages
class Numbers {
public:
    std::uint64_t below(std::uint64_t bound) noexcept {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 7;
        state_ ^= state_ << 17;
        return state_ % bound;
    }

private:
    std::uint64_t state_ = 42;
};

constexpr ClOrdId session_id{'0', '0', '0', '0', '0', '0', '0', '7', '0', '1', ' ', ' ', ' ', ' '};

template <class Message>
Message varied(Numbers& numbers) {
    Message message{};
    message.user_ref_num = static_cast<std::uint32_t>(numbers.below(1ULL << 32));
    message.quantity = static_cast<std::uint32_t>(1 + numbers.below(999'999));
    if constexpr (requires { message.price; }) {
        message.price = Price{static_cast<std::int64_t>(numbers.below(3'000'000))};
    }
    if constexpr (requires { message.side; }) {
        message.side = numbers.below(2) == 0 ? ouch::Side::buy : ouch::Side::sell;
    }
    if constexpr (requires { message.cl_ord_id; }) {
        message.cl_ord_id = session_id;
    }
    return message;
}

template <class Message>
constexpr std::size_t packet_bytes = soup::header_bytes + Message::bytes;

// Times each(i) for every message index, passes times a sample
template <class Each>
void time_each(std::span<double> samples, Each each) {
    for (double& sample : samples) {
        const std::uint64_t start = ticks_start();
        for (std::size_t pass = 0; pass < passes; ++pass) {
            for (std::size_t i = 0; i < count; ++i) {
                each(i);
            }
        }
        sample = ticks_to_ns(ticks_stop() - start) / static_cast<double>(passes * count);
    }
}

const std::vector<ouch::EnterOrder>& orders() {
    static const std::vector<ouch::EnterOrder> all = [] {
        Numbers numbers;
        std::vector<ouch::EnterOrder> out;
        out.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            out.push_back(varied<ouch::EnterOrder>(numbers));
        }
        return out;
    }();
    return all;
}

using OrderPacket = std::array<std::byte, packet_bytes<ouch::EnterOrder>>;

void encode_order(std::span<double> samples) {
    const std::vector<ouch::EnterOrder>& all = orders();
    alignas(cache_line) OrderPacket out{};
    time_each(samples, [&](std::size_t i) {
        keep(&all[i]);
        encode(all[i], soup::start_packet(soup::SoupType::unsequenced, std::span(out)));
        keep(out.data());
    });
}

void copy_order(std::span<double> samples) {
    std::vector<OrderPacket> packets(count);
    for (std::size_t i = 0; i < count; ++i) {
        encode(orders()[i],
               soup::start_packet(soup::SoupType::unsequenced, std::span(packets[i])));
    }
    alignas(cache_line) OrderPacket out{};
    time_each(samples, [&](std::size_t i) {
        std::memcpy(out.data(), packets[i].data(), out.size());
        keep(out.data());
    });
}

template <class Message>
const std::vector<std::array<std::byte, Message::bytes>>& encoded() {
    static const auto all = [] {
        Numbers numbers;
        std::vector<std::array<std::byte, Message::bytes>> out(count);
        for (auto& bytes : out) {
            encode(varied<Message>(numbers), bytes);
        }
        return out;
    }();
    return all;
}

// Takes the whole message, as a thread does when it records what it received
struct Keeps {
    template <class Message>
    void on(const Message& message) {
        const Message kept = message;
        keep(&kept);
    }
};

template <class Message>
void decode_answer(std::span<double> samples) {
    const auto& all = encoded<Message>();
    Keeps handler;
    std::uint64_t refused = 0;
    time_each(samples, [&](std::size_t i) {
        refused += ouch::dispatch_from_venue(all[i], handler) == Dispatch::handled ? 0 : 1;
    });
    if (refused != 0) {
        fail("dispatch refused an answer");
    }
}

template <class Message>
void copy_answer(std::span<double> samples) {
    const auto& all = encoded<Message>();
    alignas(cache_line) std::array<std::byte, Message::bytes> out{};
    time_each(samples, [&](std::size_t i) {
        std::memcpy(out.data(), all[i].data(), out.size());
        keep(out.data());
    });
}

// Answers as a busy thread sees them: half executions, the rest acceptances and cancels
const std::vector<std::byte>& answer_stream() {
    static const std::vector<std::byte> stream = [] {
        Numbers numbers;
        std::vector<std::byte> out;
        const auto append = [&out](const auto& message) {
            std::array<std::byte, packet_bytes<std::remove_cvref_t<decltype(message)>>> packet;
            encode(message, soup::start_packet(soup::SoupType::sequenced, std::span(packet)));
            out.insert(out.end(), packet.begin(), packet.end());
        };
        for (std::size_t i = 0; i < count; ++i) {
            switch (numbers.below(4)) {
            case 0:
                append(varied<ouch::OrderAccepted>(numbers));
                break;
            case 1:
                append(varied<ouch::OrderCanceled>(numbers));
                break;
            default:
                append(varied<ouch::OrderExecuted>(numbers));
            }
        }
        return out;
    }();
    return stream;
}

constexpr std::size_t read_bytes = 400;

// Times passes over the stream in reads of read_bytes, in ns an answer
template <class Read>
void time_reads(std::span<double> samples, Read read) {
    const std::span<const std::byte> stream = answer_stream();
    for (double& sample : samples) {
        const std::uint64_t start = ticks_start();
        for (std::size_t pass = 0; pass < passes; ++pass) {
            for (std::size_t at = 0; at < stream.size(); at += read_bytes) {
                read(stream.subspan(at, std::min(read_bytes, stream.size() - at)));
            }
        }
        sample = ticks_to_ns(ticks_stop() - start) / static_cast<double>(passes * count);
    }
}

// Everything between a TCP read and the handler: reassemble, check the packet, decode
void answers(std::span<double> samples) {
    soup::Reassembler reassembler;
    Keeps handler;
    std::uint64_t handled = 0;
    time_reads(samples, [&](std::span<const std::byte> bytes) {
        std::memcpy(reassembler.space().data(), bytes.data(), bytes.size());
        reassembler.received(bytes.size());
        while (const auto packet = reassembler.next()) {
            if (packet->type == soup::SoupType::sequenced && soup::well_formed(*packet) &&
                ouch::dispatch_from_venue(packet->payload, handler) == Dispatch::handled) {
                ++handled;
            }
        }
    });
    if (handled != samples.size() * passes * count) {
        fail("an answer was lost or refused");
    }
}

void copy_reads(std::span<double> samples) {
    alignas(cache_line) std::array<std::byte, read_bytes> out{};
    time_reads(samples, [&](std::span<const std::byte> bytes) {
        std::memcpy(out.data(), bytes.data(), bytes.size());
        keep(out.data());
    });
}

constexpr std::array benches{
    Bench{"encode_order", encode_order, copy_order, 200},
    Bench{"decode_executed", decode_answer<ouch::OrderExecuted>, copy_answer<ouch::OrderExecuted>,
          200},
    Bench{"decode_accepted", decode_answer<ouch::OrderAccepted>, copy_answer<ouch::OrderAccepted>,
          200},
    Bench{"answers", answers, copy_reads, 200},
};

}  // namespace

int main(int argc, char** argv) { return bench_main(argc, argv, benches); }
