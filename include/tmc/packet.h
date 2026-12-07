#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>

namespace tmc {

inline constexpr std::uint32_t kMagic = 0x544D4331; // "TMC1"
inline constexpr std::size_t  kHeaderSize  = 22;
inline constexpr std::size_t  kMaxPayload  = 1400;
inline constexpr std::size_t  kMaxPacketSize = kHeaderSize + kMaxPayload;

struct Packet {
    std::uint32_t magic = 0;
    std::uint16_t node_id = 0;
    std::uint32_t seq = 0;
    std::uint64_t timestamp_us = 0;
    std::uint32_t payload_len = 0;
    std::vector<std::uint8_t> payload;
};

// Чтение/запись little-endian побайтово: без reinterpret_cast и без ставки
// на выравнивание структур. Одинаково корректно на любом_endian-хосте.
std::uint16_t read_u16(const std::uint8_t* p);
std::uint32_t read_u32(const std::uint8_t* p);
std::uint64_t read_u64(const std::uint8_t* p);

void write_u16(std::uint8_t* p, std::uint16_t v);
void write_u32(std::uint8_t* p, std::uint32_t v);
void write_u64(std::uint8_t* p, std::uint64_t v);

// Разбор пакета: валидация magic, длины, лимита payload.
// Допускает лишние байты в конце буфера (UDP datagram может быть больше).
bool parse_packet(const std::uint8_t* data, std::size_t size, Packet& out);
std::vector<std::uint8_t> build_packet(const Packet& pkt);

} // namespace tmc
