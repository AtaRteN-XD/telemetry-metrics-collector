#pragma once
// Windows-only адаптер последовательного порта (как и весь проект).
// Порт открывается через \\.\COMx — так открываются и COM10+.
// Конфигурация: 8N1, без аппаратного управления потоком.
//
// Роль канала: serial — поток телеметрии. Логи синхронизации (1 Гц)
// идут отдельным потоком через UdpReceiver.
//
// Кадрирование — SLIP (tmc/slip.h). Внутри кадра — пакет телеметрии
// из docs/protocol.md. ЭКСТЕНШН-ПУНКТ: формат пакета зашит в
// include/tmc/packet.h и docs/protocol.md; при его расширении адаптер
// менять не нужно — SLIP прозрачен для содержимого кадра.

#include "tmc/slip.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace tmc {

class SerialReceiver {
public:
    SerialReceiver() = default;
    ~SerialReceiver();
    SerialReceiver(const SerialReceiver&) = delete;
    SerialReceiver& operator=(const SerialReceiver&) = delete;

    // Открывает порт (например, "COM3"): 8N1, скорость baud.
    // false — порт занят или такого устройства нет.
    bool open(const char* port, std::uint32_t baud);
    void close();
    bool is_open() const { return handle_ != nullptr; }

    // Неблокирующая вычитка. Возвращает длину очередного собранного кадра
    // (>0) и кладёт его в buf; 0 — готовых кадров нет. Вызывайте в цикле,
    // пока не получите 0: внутри кадры собираются из потока байтов.
    int recv(std::uint8_t* buf, std::size_t cap);

    // Ошибки кадрирования SLIP — артефакты линии, не потери радиоканала.
    std::uint64_t framing_errors() const;

private:
    // void* вместо HANDLE, чтобы не тянуть windows.h в публичный заголовок.
    void* handle_ = nullptr;
    SlipParser slip_;
    std::deque<std::vector<std::uint8_t>> ready_;
    std::vector<std::uint8_t> scratch_;   // буфер для slip_.feed()
};

} // namespace tmc
