#pragma once
#include <cstdint>
#include <string>

namespace tmc {

struct Options {
    // --- UDP-канал: логи синхронизации (1 Гц) ---
    std::uint16_t port = 5005;   // UDP-порт приёмника

    // --- Serial-канал: поток телеметрии ---
    // Пустая строка = serial не используется. Это ключи только ТРАНСПОРТА:
    // формат пакета зашит в include/tmc/packet.h и docs/protocol.md
    // (заголовок 22 байта, magic 0x544D4331) и от CLI не зависит.
    std::string   serial_port;          // например "COM3"
    std::uint32_t serial_baud = 115200;

    std::string   output;               // путь CSV (пусто — только консоль)
    int           duration_sec = 0;     // 0 = работать до Ctrl+C
};

bool parse_args(int argc, char** argv, Options& opts);
void print_usage(const char* program);

} // namespace tmc
