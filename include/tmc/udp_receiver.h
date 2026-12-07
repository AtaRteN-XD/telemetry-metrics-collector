#pragma once
// Windows-only адаптер UDP. Проект сознательно не кроссплатформенный.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace tmc {

class UdpReceiver {
public:
    // Поднимает WSA, создаёт UDP-сокет, биндит на порт.
    // SO_RCVBUF 1 МБ — иначе пики телеметрии теряются в системном буфере.
    bool open(std::uint16_t port);
    void close();
    SOCKET fd() const { return fd_; }
    // Возвращает >0 — размер принятой дейтаграммы, 0/ошибка — данных нет.
    int recv(std::uint8_t* buf, std::size_t cap);

private:
    SOCKET fd_ = INVALID_SOCKET;
    bool wsa_up_ = false;
};

} // namespace tmc
