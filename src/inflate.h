#pragma once
// Raw DEFLATE (RFC 1951) and CRC-32, for the .crx / .zip packages of extensions (src/extension-package.h). Bounded:
// `maxOut` caps the inflated size, a malformed stream is refused. Moved here from the removed agents' runtime
//, unchanged.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <cstring>
#include <memory>
#include <string>

namespace Deflate {
struct BitReader {
    const unsigned char* start;
    const unsigned char* p;
    const unsigned char* end;
    std::uint64_t buf = 0;
    int count = 0;
    bool bad = false;
    BitReader(const unsigned char* data, std::size_t size) : start(data), p(data), end(data + size) {}
    void Fill() {
        while (count <= 56 && p < end) {
            buf |= std::uint64_t(*p++) << count;
            count += 8;
        }
    }
    std::uint32_t Peek(int n) {
        if (count < n) Fill();
        return std::uint32_t(buf & ((std::uint64_t(1) << n) - 1));
    }
    void Drop(int n) {
        if (n > count) {  // reading past the end of the input
            bad = true;
            buf = 0;
            count = 0;
            return;
        }
        buf >>= n;
        count -= n;
    }
    std::uint32_t Take(int n) {
        const std::uint32_t v = Peek(n);
        Drop(n);
        return v;
    }
    std::size_t Consumed() const { return std::size_t(p - start) - std::size_t(count / 8); }
};
struct Huffman {
    static constexpr int FastBits = 10;
    std::uint16_t fast[1 << FastBits];  // (symbol << 4) | length ; 0 = a longer code
    std::uint16_t count[16];
    std::uint16_t symbol[288];
    bool Build(const std::uint8_t* lengths, int n) {
        std::memset(count, 0, sizeof count);
        std::memset(fast, 0, sizeof fast);
        for (int i = 0; i < n; ++i) ++count[lengths[i]];
        count[0] = 0;
        int left = 1;
        for (int len = 1; len <= 15; ++len) {
            left <<= 1;
            left -= count[len];
            if (left < 0) return false;  // more codes than the lengths allow
        }
        std::uint16_t offs[16];
        offs[1] = 0;
        for (int len = 1; len < 15; ++len) offs[len + 1] = std::uint16_t(offs[len] + count[len]);
        for (int s = 0; s < n; ++s)
            if (lengths[s]) symbol[offs[lengths[s]]++] = std::uint16_t(s);
        unsigned next[16] = {};
        unsigned code = 0;
        for (int len = 1; len <= 15; ++len) {
            code = (code + count[len - 1]) << 1;
            next[len] = code;
        }
        for (int s = 0; s < n; ++s) {
            const int len = lengths[s];
            if (!len) continue;
            const unsigned c = next[len]++;
            if (len > FastBits) continue;
            unsigned rev = 0;
            for (int b = 0; b < len; ++b) rev |= ((c >> b) & 1u) << (len - 1 - b);
            for (unsigned k = rev; k < (1u << FastBits); k += 1u << len) fast[k] = std::uint16_t((s << 4) | len);
        }
        return true;
    }
    int Decode(BitReader& in) const {
        const std::uint32_t bits = in.Peek(15);
        const unsigned e = fast[bits & ((1u << FastBits) - 1)];
        if (e) {
            in.Drop(int(e & 15));
            return int(e >> 4);
        }
        int code = 0, first = 0, index = 0;
        for (int len = 1; len <= 15; ++len) {
            code |= int((bits >> (len - 1)) & 1u);
            const int c = count[len];
            if (code - c < first) {
                in.Drop(len);
                return symbol[index + (code - first)];
            }
            index += c;
            first += c;
            first <<= 1;
            code <<= 1;
        }
        return -1;
    }
};
using Sink = std::function<bool(const char* data, std::size_t size)>;
// Inflates into `out`. With a sink, `out` is only a window: everything but the last 32 KiB is handed over as it
// grows, and the rest at the end. `consumed` receives the input bytes used.
inline bool InflateStream(const unsigned char* data, std::size_t size, std::string& out, std::uint64_t maxOut, std::size_t* consumed, const Sink* sink) {
    static const std::uint16_t lengthBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const std::uint8_t lengthExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const std::uint16_t distBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const std::uint8_t distExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    constexpr std::size_t Window = 32768, FlushAt = 4u << 20;
    BitReader in(data, size);
    std::uint64_t flushed = 0;
    auto lenCode = std::make_unique<Huffman>();
    auto distCode = std::make_unique<Huffman>();
    const auto flush = [&](bool all) {
        if (!sink) return true;
        const std::size_t keep = all ? 0 : Window;
        if (out.size() <= keep) return true;
        const std::size_t n = out.size() - keep;
        if (!(*sink)(out.data(), n)) return false;
        flushed += n;
        out.erase(0, n);
        return true;
    };
    for (bool final = false; !final;) {
        final = in.Take(1) != 0;
        const unsigned type = in.Take(2);
        if (in.bad) return false;
        if (type == 0) {
            in.Drop(in.count & 7);
            const unsigned len = in.Take(16), nlen = in.Take(16);
            if (in.bad || len != ((~nlen) & 0xFFFFu)) return false;
            if (flushed + out.size() + len > maxOut) return false;
            for (unsigned i = 0; i < len; ++i) out.push_back(char(in.Take(8)));
            if (in.bad) return false;
        } else if (type == 1 || type == 2) {
            std::uint8_t lengths[320];
            if (type == 1) {
                int i = 0;
                for (; i < 144; ++i) lengths[i] = 8;
                for (; i < 256; ++i) lengths[i] = 9;
                for (; i < 280; ++i) lengths[i] = 7;
                for (; i < 288; ++i) lengths[i] = 8;
                if (!lenCode->Build(lengths, 288)) return false;
                for (i = 0; i < 30; ++i) lengths[i] = 5;
                if (!distCode->Build(lengths, 30)) return false;
            } else {
                static const std::uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
                const int nlen = int(in.Take(5)) + 257, ndist = int(in.Take(5)) + 1, ncode = int(in.Take(4)) + 4;
                if (in.bad || nlen > 286 || ndist > 30) return false;
                std::uint8_t codeLengths[19] = {};
                for (int i = 0; i < ncode; ++i) codeLengths[order[i]] = std::uint8_t(in.Take(3));
                Huffman meta;
                if (!meta.Build(codeLengths, 19)) return false;
                int index = 0;
                while (index < nlen + ndist) {
                    const int sym = meta.Decode(in);
                    if (sym < 0 || in.bad) return false;
                    if (sym < 16) {
                        lengths[index++] = std::uint8_t(sym);
                        continue;
                    }
                    int repeat, value = 0;
                    if (sym == 16) {
                        if (!index) return false;
                        value = lengths[index - 1];
                        repeat = 3 + int(in.Take(2));
                    } else if (sym == 17) {
                        repeat = 3 + int(in.Take(3));
                    } else {
                        repeat = 11 + int(in.Take(7));
                    }
                    if (index + repeat > nlen + ndist) return false;
                    while (repeat--) lengths[index++] = std::uint8_t(value);
                }
                if (in.bad || !lengths[256]) return false;  // no end-of-block code
                if (!lenCode->Build(lengths, nlen) || !distCode->Build(lengths + nlen, ndist)) return false;
            }
            for (;;) {
                int sym = lenCode->Decode(in);
                if (sym < 0 || in.bad) return false;
                if (sym < 256) {
                    out.push_back(char(sym));
                } else if (sym == 256) {
                    break;
                } else {
                    sym -= 257;
                    if (sym >= 29) return false;
                    const std::size_t len = lengthBase[sym] + in.Take(lengthExtra[sym]);
                    const int d = distCode->Decode(in);
                    if (d < 0 || d >= 30) return false;
                    const std::size_t dist = distBase[d] + in.Take(distExtra[d]);
                    if (in.bad || dist > out.size()) return false;  // the window always holds the last 32 KiB
                    const std::size_t pos = out.size();
                    out.resize(pos + len);
                    char* dst = &out[pos];
                    const char* src = dst - dist;
                    for (std::size_t i = 0; i < len; ++i) dst[i] = src[i];
                }
                if (out.size() >= FlushAt) {
                    if (flushed + out.size() > maxOut) return false;
                    if (!flush(false)) return false;
                }
            }
        } else {
            return false;
        }
        if (flushed + out.size() > maxOut) return false;
    }
    if (in.bad) return false;
    if (consumed) *consumed = in.Consumed();
    return flush(true);
}

inline std::uint32_t Crc32(const void* data, std::size_t size, std::uint32_t crc = 0) {
    static std::uint32_t table[256];
    static const bool ready = [] {
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        return true;
    }();
    (void)ready;
    const auto* p = static_cast<const unsigned char*>(data);
    crc = ~crc;
    for (std::size_t i = 0; i < size; ++i) crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

inline bool Inflate(const unsigned char* in, std::size_t inSize, std::string& out, std::size_t maxOut) {
    out.clear();
    return InflateStream(in, inSize, out, maxOut, nullptr, nullptr);
}

} // namespace Deflate
