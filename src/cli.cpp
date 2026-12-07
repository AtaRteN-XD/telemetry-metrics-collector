#include "cli.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace tmc {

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
            const long p = std::strtol(v, nullptr, 10);
            if (p <= 0 || p > 65535) {
                std::fprintf(stderr, "tmc: некорректный порт %s\n", v);
                return false;
            }
            opts.port = static_cast<std::uint16_t>(p);
        } else if (std::strcmp(a, "--output") == 0) {
            const char* v = need_value("путь к CSV");
            if (!v) return false;
            opts.output = v;
        } else if (std::strcmp(a, "--duration") == 0) {
            const char* v = need_value("секунды");
            if (!v) return false;
            opts.duration_sec = static_cast<int>(std::strtol(v, nullptr, 10));
        } else {
            std::fprintf(stderr, "tmc: неизвестный аргумент %s\n", a);
            return false;
        }
    }
    return true;
}

void print_usage(const char* program) {
    std::fprintf(stderr,
        "Использование: %s [--port N] [--output файл.csv] [--duration сек]\n"
        "  --port N        UDP-порт приёмника (по умолчанию 5005)\n"
        "  --output путь   записать сводку в CSV\n"
        "  --duration сек  остановиться через N секунд (0 = до Ctrl+C)\n",
        program);
}

} // namespace tmc
