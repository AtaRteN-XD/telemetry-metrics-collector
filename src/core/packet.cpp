#include "tmc/packet.h"

namespace tmc {

std::uint16_t read_u16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0]) |
           (static_cast<std::uint16_t>(p[1]) << 8);
}

std::uint32_t read_u32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t read_u64(const std::uint8_t* p) {
    std::uint64_t v = 0;
    for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
    return v;
}

void write_u16(std::uint8_t* p, std::uint16_t v) {
    p[0] = static_cast<std::uint8_t>(v & 0xFF);
    p[1] = static_cast<std::uint8_t>(v >> 8);
}

void write_u32(std::uint8_t* p, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF);
}

void write_u64(std::uint8_t* p, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) p[i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF);
}

bool parse_packet(const std::uint8_t* data, std::size_t size, Packet& out) {
    if (!data || size < kHeaderSize) return false;
    out.magic = read_u32(data);
    if (out.magic != kMagic) return false;
    out.node_id      = read_u16(data + 4);
    out.seq          = read_u32(data + 6);
    out.timestamp_us = read_u64(data + 10);
    out.payload_len  = read_u32(data + 18);
    if (out.payload_len > kMaxPayload) return false;
    if (size < kHeaderSize + out.payload_len) return false;
    out.payload.assign(data + kHeaderSize, data + kHeaderSize + out.payload_len);
    return true;
}

std::vector<std::uint8_t> build_packet(const Packet& pkt) {
    std::vector<std::uint8_t> out(kHeaderSize + pkt.payload.size());
    write_u32(out.data(), kMagic);
    write_u16(out.data() + 4, pkt.node_id);
    write_u32(out.data() + 6, pkt.seq);
    write_u64(out.data() + 10, pkt.timestamp_us);
    write_u32(out.data() + 18, static_cast<std::uint32_t>(pkt.payload.size()));
    for (std::size_t i = 0; i < pkt.payload.size(); ++i)
        out[kHeaderSize + i] = pkt.payload[i];
    return out;
}

} // namespace tmc
