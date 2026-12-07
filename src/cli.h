#pragma once
#include <cstdint>
#include <string>

namespace tmc {

struct Options {
    std::uint16_t port = 5005;   // UDP-порт приёмника
    std::string   output;        // путь CSV (пусто — только консоль)
    int           duration_sec = 0; // 0 = работать до Ctrl+C
};

bool parse_args(int argc, char** argv, Options& opts);
void print_usage(const char* program);

} // namespace tmc
