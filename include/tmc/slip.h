#pragma once
// SLIP-кадрирование (RFC 1055) — платформо-независимая часть serial-канала.
// Живёт в tmc_core, чтобы юнит-тесты могли проверять его без Windows API.
//
// Кадр:  <0xC0> байты пакета <0xC0>
// Внутри: 0xC0 -> 0xDB 0xDC, 0xDB -> 0xDB 0xDD.
//
// SLIP-слой ничего не знает о содержимом кадра: внутри лежит бинарный
// пакет телеметрии из docs/protocol.md (заголовок 22 байта, magic
// 0x544D4331, формат <IHIQI). ЭКСТЕНШН-ПУНКТ: при добавлении полей в пакет
// (timestamp, RSSI, session_id и т.п.) менять нужно только
// include/tmc/packet.h и docs/protocol.md — этот слой и адаптеры
// serial/UDP трогать не требуется.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace tmc {

class SlipParser {
public:
    // Передаёт один байт входного потока. При завершении кадра возвращает
    // true и ЗАМЕНЯЕТ содержимое out кадром; при всех остальных исходах
    // out не трогается (содержимое из прошлого вызова недействительно,
    // если новый вызов вернул false — меняет out только доставка кадра).
    bool feed(std::uint8_t byte, std::vector<std::uint8_t>& out);

    // Полный сброс: после него всё до первого 0xC0 считается мусором.
    void reset();

    // Счётчик ошибок кадрирования: обрезанный escape, недопустимая пара
    // 0xDB 0xC0, превышение лимита длины. Это артефакты линии и USB-UART,
    // а не потери радиоканала — в сводке учитываются отдельно от lost.
    std::uint64_t errors() const { return errors_; }

private:
    std::vector<std::uint8_t> frame_;
    bool esc_ = false;
    bool frame_started_ = false;   // до первого 0xC0 поток считается мусором
    std::uint64_t errors_ = 0;

    static constexpr std::size_t kMaxFrame = 4096;
};

} // namespace tmc
