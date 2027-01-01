// The inverse of zlib's compress(): bit reader, canonical Huffman codes, and the copies they describe.
// Everything it reads comes from a program's output, so each length is checked before it is used.
#include "inflate.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace agentdesk::terminal {

namespace {

constexpr int kMaxCodeBits = 15;

// Bits of the stream, lowest first. Past the end it returns zeros and remembers that it did.
class BitReader {
public:
    explicit BitReader(std::string_view in) : in_(in) {}

    std::uint32_t bits(int n) {
        while (held_ < n) {
            std::uint32_t byte = 0;
            if (pos_ < in_.size())
                byte = static_cast<unsigned char>(in_[pos_++]);
            else
                past_end_ = true;
            hold_ |= byte << held_;
            held_ += 8;
        }
        const std::uint32_t v = hold_ & ((1u << n) - 1u);
        hold_ >>= n;
        held_ -= n;
        return v;
    }
    void to_byte_boundary() {
        hold_ = 0;
        held_ = 0;  // never holds a whole unread byte between calls: bits() reads one at a time
    }
    // `n` whole bytes, only at a byte boundary; empty when fewer are left.
    std::string_view bytes(std::size_t n) {
        if (in_.size() - pos_ < n) {
            past_end_ = true;
            return {};
        }
        const auto out = in_.substr(pos_, n);
        pos_ += n;
        return out;
    }
    [[nodiscard]] bool past_end() const { return past_end_; }

private:
    std::string_view in_;
    std::size_t pos_ = 0;
    std::uint32_t hold_ = 0;
    int held_ = 0;
    bool past_end_ = false;
};

// A canonical Huffman code: how many codes have each length, and the symbols in code order.
class Huffman {
public:
    // False when the lengths ask for more codes than there are.
    bool build(std::span<const std::uint8_t> lengths) {
        count_.fill(0);
        for (const auto n : lengths)
            ++count_[n];
        count_[0] = 0;
        int left = 1;
        for (int n = 1; n <= kMaxCodeBits; ++n) {
            left = left * 2 - count_[static_cast<std::size_t>(n)];
            if (left < 0)
                return false;
        }
        std::array<int, kMaxCodeBits + 2> at{};
        for (std::size_t n = 1; n <= kMaxCodeBits; ++n)
            at[n + 1] = at[n] + count_[n];
        for (std::size_t s = 0; s < lengths.size(); ++s)
            if (lengths[s] != 0)
                symbols_[static_cast<std::size_t>(at[lengths[s]]++)] = static_cast<std::uint16_t>(s);
        return true;
    }
    // The next symbol, or -1 when the bits are no code.
    int read(BitReader& in) const {
        int code = 0, first = 0, index = 0;
        for (std::size_t n = 1; n <= kMaxCodeBits; ++n) {
            code |= static_cast<int>(in.bits(1));
            const int count = count_[n];
            if (code - first < count)
                return symbols_[static_cast<std::size_t>(index + code - first)];
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        return -1;
    }

private:
    std::array<int, kMaxCodeBits + 1> count_{};
    std::array<std::uint16_t, 288> symbols_{};
};

struct Extra {
    std::uint16_t base;
    std::uint8_t bits;
};
constexpr std::array<Extra, 29> kLengths{
    {{3, 0},  {4, 0},  {5, 0},  {6, 0},   {7, 0},   {8, 0},   {9, 0},   {10, 0},  {11, 1}, {13, 1},
     {15, 1}, {17, 1}, {19, 2}, {23, 2},  {27, 2},  {31, 2},  {35, 3},  {43, 3},  {51, 3}, {59, 3},
     {67, 4}, {83, 4}, {99, 4}, {115, 4}, {131, 5}, {163, 5}, {195, 5}, {227, 5}, {258, 0}}};
constexpr std::array<Extra, 30> kDistances{
    {{1, 0},     {2, 0},     {3, 0},     {4, 0},      {5, 1},      {7, 1},     {9, 2},     {13, 2},
     {17, 3},    {25, 3},    {33, 4},    {49, 4},     {65, 5},     {97, 5},    {129, 6},   {193, 6},
     {257, 7},   {385, 7},   {513, 8},   {769, 8},    {1025, 9},   {1537, 9},  {2049, 10}, {3073, 10},
     {4097, 11}, {6145, 11}, {8193, 12}, {12289, 12}, {16385, 13}, {24577, 13}}};

// The literals and copies of one block.
bool inflate_codes(BitReader& in, const Huffman& literals, const Huffman& distances, std::string& out,
                   std::size_t max_out) {
    for (;;) {
        const int symbol = literals.read(in);
        if (symbol < 0 || in.past_end())
            return false;
        if (symbol < 256) {
            if (out.size() >= max_out)
                return false;
            out.push_back(static_cast<char>(symbol));
            continue;
        }
        if (symbol == 256)
            return true;
        if (symbol - 257 >= static_cast<int>(kLengths.size()))
            return false;
        const auto& len = kLengths[static_cast<std::size_t>(symbol - 257)];
        const std::size_t length = len.base + in.bits(len.bits);
        const int d = distances.read(in);
        if (d < 0 || d >= static_cast<int>(kDistances.size()))
            return false;
        const auto& dist = kDistances[static_cast<std::size_t>(d)];
        const std::size_t distance = dist.base + in.bits(dist.bits);
        if (distance > out.size() || max_out - out.size() < length)
            return false;
        // Byte by byte: a copy may overlap what it writes.
        for (std::size_t i = 0; i < length; ++i)
            out.push_back(out[out.size() - distance]);
    }
}

// The two codes a dynamic block brings along, themselves Huffman coded.
bool read_codes(BitReader& in, Huffman& literals, Huffman& distances) {
    static constexpr std::array<std::uint8_t, 19> kOrder{16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                                         11, 4,  12, 3, 13, 2, 14, 1, 15};
    const std::size_t nlen = in.bits(5) + 257;
    const std::size_t ndist = in.bits(5) + 1;
    const std::size_t ncode = in.bits(4) + 4;
    if (nlen > 286 || ndist > 30)
        return false;
    std::array<std::uint8_t, 19> code_lengths{};
    for (std::size_t i = 0; i < ncode; ++i)
        code_lengths[kOrder[i]] = static_cast<std::uint8_t>(in.bits(3));
    Huffman lengths_code;
    if (!lengths_code.build(code_lengths))
        return false;
    std::array<std::uint8_t, 286 + 30> lengths{};
    for (std::size_t i = 0; i < nlen + ndist;) {
        const int symbol = lengths_code.read(in);
        if (symbol < 0 || in.past_end())
            return false;
        if (symbol < 16) {
            lengths[i++] = static_cast<std::uint8_t>(symbol);
            continue;
        }
        std::uint8_t repeated = 0;
        std::size_t times = 0;
        if (symbol == 16) {
            if (i == 0)
                return false;
            repeated = lengths[i - 1];
            times = 3 + in.bits(2);
        } else {
            times = symbol == 17 ? 3 + in.bits(3) : 11 + in.bits(7);
        }
        if (i + times > nlen + ndist)
            return false;
        std::fill_n(lengths.begin() + static_cast<std::ptrdiff_t>(i), times, repeated);
        i += times;
    }
    return lengths[256] != 0 && literals.build(std::span(lengths).first(nlen)) &&
           distances.build(std::span(lengths).subspan(nlen, ndist));
}

std::uint32_t adler32(std::string_view data) {
    std::uint32_t a = 1, b = 0;
    while (!data.empty()) {
        const std::size_t n = std::min<std::size_t>(data.size(), 5552);  // no overflow before the modulo
        for (const char c : data.substr(0, n)) {
            a += static_cast<unsigned char>(c);
            b += a;
        }
        a %= 65521;
        b %= 65521;
        data.remove_prefix(n);
    }
    return (b << 16) | a;
}

}  // namespace

std::optional<std::string> inflate_zlib(std::string_view in, std::size_t max_out) {
    BitReader reader(in);
    const std::uint32_t method = reader.bits(8);
    const std::uint32_t flags = reader.bits(8);
    // Deflate with a window of at most 32 KiB, a valid header check, and no preset dictionary.
    if ((method & 0x0Fu) != 8 || (method >> 4) > 7 || (method * 256 + flags) % 31 != 0 ||
        (flags & 0x20u) != 0)
        return std::nullopt;
    std::string out;
    bool last = false;
    while (!last) {
        last = reader.bits(1) != 0;
        const std::uint32_t type = reader.bits(2);
        if (type == 0) {
            reader.to_byte_boundary();
            const std::uint32_t length = reader.bits(16);
            const std::uint32_t check = reader.bits(16);
            if (reader.past_end() || (length ^ 0xFFFFu) != check || max_out - out.size() < length)
                return std::nullopt;
            const auto stored = reader.bytes(length);
            if (stored.size() != length)
                return std::nullopt;
            out.append(stored);
            continue;
        }
        Huffman literals, distances;
        if (type == 1) {
            std::array<std::uint8_t, 288> fixed{};
            for (std::size_t i = 0; i < fixed.size(); ++i)
                fixed[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            std::array<std::uint8_t, 30> five{};
            five.fill(5);
            if (!literals.build(fixed) || !distances.build(five))
                return std::nullopt;
        } else if (type != 2 || !read_codes(reader, literals, distances)) {
            return std::nullopt;
        }
        if (!inflate_codes(reader, literals, distances, out, max_out))
            return std::nullopt;
    }
    reader.to_byte_boundary();
    std::uint32_t sum = 0;
    for (int i = 0; i < 4; ++i)
        sum = (sum << 8) | reader.bits(8);
    if (reader.past_end() || sum != adler32(out))
        return std::nullopt;
    return out;
}

}  // namespace agentdesk::terminal
