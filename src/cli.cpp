#include "cli.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace tmc {
namespace {

// Строгий разбор целого: строка целиком должна быть числом
// (strtol("500abc") молча вернул бы 500 — так не пускаем).
bool parse_int(const char* s, long& out) {
    if (s == nullptr || *s == '\0') return false;
    errno = 0;
    char* end = nullptr;
    const long v = std::strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') return false;
    out = v;
    return true;
}

} // namespace

bool parse_args(int argc, char** argv, Options& opts) {
    for (int i = 1; i < argc; ++i) {
        const char* a = argv[i];
        auto need_value = [&](const char* what) -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "tmc: после %s ожидается значение (%s)\n", a, what);
                return nullptr;
            }
            return argv[++i];
        };
        if (std::strcmp(a, "-h") == 0 || std::strcmp(a, "--help") == 0) {
            return false;
        } else if (std::strcmp(a, "--port") == 0) {
            const char* v = need_value("число 1-65535");
            if (!v) return false;
            long p = 0;
            if (!parse_int(v, p) || p <= 0 || p > 65535) {
                std::fprintf(stderr, "tmc: некорректный порт %s\n", v);
                return false;
            }
            opts.port = static_cast<std::uint16_t>(p);
        } else if (std::strcmp(a, "--serial") == 0) {
            const char* v = need_value("имя COM-порта, например COM3");
            if (!v) return false;
            opts.serial_port = v;
        } else if (std::strcmp(a, "--baud") == 0) {
            const char* v = need_value("скорость порта, например 115200");
            if (!v) return false;
            long b = 0;
            if (!parse_int(v, b) || b <= 0 || b > 4000000) {
                std::fprintf(stderr, "tmc: некорректная скорость %s\n", v);
                return false;
            }
            opts.serial_baud = static_cast<std::uint32_t>(b);
        } else if (std::strcmp(a, "--output") == 0) {
            const char* v = need_value("путь к CSV");
            if (!v) return false;
            opts.output = v;
            if (std::filesystem::path(opts.output).empty()) {
                std::fprintf(stderr, "tmc: пустой путь --output\n");
                return false;
            }
        } else if (std::strcmp(a, "--duration") == 0) {
            const char* v = need_value("секунды");
            if (!v) return false;
            long d = 0;
            if (!parse_int(v, d) || d < 0) {
                std::fprintf(stderr, "tmc: некорректная длительность %s\n", v);
                return false;
            }
            opts.duration_sec = static_cast<int>(d);
        } else {
            std::fprintf(stderr, "tmc: неизвестный аргумент %s\n", a);
            return false;
        }
    }
    return true;
}

void print_usage(const char* program) {
    std::fprintf(stderr,
        "Использование: %s [--port N] [--serial COMx] [--baud N]\n"
        "                         [--output файл.csv] [--duration сек]\n"
        "  --port N        UDP-порт логов синхронизации (по умолчанию 5005)\n"
        "  --serial COMx   COM-порт телеметрии (опционально, ESP32 и т.п.)\n"
        "  --baud N        скорость COM-порта (по умолчанию 115200)\n"
        "  --output путь   записать сводку в CSV\n"
        "  --duration сек  остановиться через N секунд (0 = до Ctrl+C)\n",
        program);
}

} // namespace tmc
