// Юнит-тест SLIP-парсера: граничные случаи кадрирования.
// Запускается через CTest: add_test(NAME slip COMMAND slip_test)

#include "tmc/slip.h"

#include <windows.h>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

tmc::SlipParser p;
std::vector<std::uint8_t> frame;

std::size_t feed_bytes(const std::uint8_t* data, std::size_t n) {
    std::size_t frames = 0;
    for (std::size_t i = 0; i < n; ++i)
        if (p.feed(data[i], frame))
            ++frames;
    return frames;
}

void expect_frames(const std::uint8_t* data, std::size_t n,
                   std::size_t expected, const char* what) {
    p.reset();
    const std::size_t got = feed_bytes(data, n);
    if (got != expected) {
        std::fprintf(stderr, "FAIL: %s: ожидалось %zu кадров, получено %zu\n",
                     what, expected, got);
        std::exit(1);
    }
}

} // namespace

int main() {
    SetConsoleOutputCP(CP_UTF8);
    const std::uint8_t end = 0xC0;

    // 1. Мусор до первого END игнорируется, затем обычный кадр.
    {
        const std::uint8_t in[] = {0xAA, 0xBB, end, 0x01, 0x02, 0x03, end};
        expect_frames(in, sizeof(in), 1, "мусор до первого END");
        assert(frame.size() == 3 && frame[0] == 0x01 && frame[2] == 0x03);
    }

    // 2. Двойной END подряд — пустые разделители, кадр один.
    {
        const std::uint8_t in[] = {end, end, 0x11, end, end};
        expect_frames(in, sizeof(in), 1, "двойной END");
        assert(frame.size() == 1 && frame[0] == 0x11);
    }

    // 3. Эскейп END: payload содержит 0xC0 -> 0xDB 0xDC.
    {
        const std::uint8_t in[] = {end, 0xA1, 0xDB, 0xDC, 0xA2, end};
        expect_frames(in, sizeof(in), 1, "эскейп END");
        assert(frame.size() == 3 && frame[1] == 0xC0);
    }

    // 4. Эскейп ESC: payload содержит 0xDB -> 0xDB 0xDD.
    {
        const std::uint8_t in[] = {end, 0xB1, 0xDB, 0xDD, 0xB2, end};
        expect_frames(in, sizeof(in), 1, "эскейп ESC");
        assert(frame.size() == 3 && frame[1] == 0xDB);
    }

    // 5. Обрезанный escape-байт перед END — ошибка кадрирования, кадра нет.
    {
        const std::uint8_t in[] = {end, 0x01, 0xDB, end};
        expect_frames(in, sizeof(in), 0, "обрезанный escape");
        assert(p.errors() == 1);
    }

    // 6. Недопустимая пара 0xDB 0xC0 — ошибка, кадр отброшен целиком.
    {
        const std::uint8_t in[] = {end, 0x01, 0x02, 0xDB, 0xC0, 0x03, end};
        expect_frames(in, sizeof(in), 0, "0xDB 0xC0");
        assert(p.errors() == 1);
    }

    // 7. Два кадра в одном чанке данных.
    {
        const std::uint8_t in[] = {end, 0x01, end, end, 0x02, end};
        expect_frames(in, sizeof(in), 2, "два кадра");
    }

    // 8. Кадр длиннее kMaxFrame — ошибка, поток ждёт ближайший END.
    {
        std::vector<std::uint8_t> big;
        big.push_back(end);
        for (int i = 0; i < 5000; ++i)
            big.push_back(0x00); // > kMaxFrame (4096)
        big.push_back(end);
        expect_frames(big.data(), big.size(), 0, "слишком длинный кадр");
        assert(p.errors() == 1);
    }

    std::printf("slip_test: все проверки пройдены\n");
    return 0;
}
