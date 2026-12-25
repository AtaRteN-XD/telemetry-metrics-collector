#include "tmc/serial_receiver.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstring>
#include <string>

namespace tmc {
namespace {
constexpr DWORD kReadChunk   = 4096;   // размер чанка ReadFile
constexpr DWORD kDriverQueue = 65536;  // очередь драйвера: при опросе 50 мс
                                       // на 115200 бод копится до ~600 байт
} // namespace

SerialReceiver::~SerialReceiver() { close(); }

bool SerialReceiver::open(const char* port, std::uint32_t baud) {
    if (handle_ != nullptr)
        return true; // уже открыт

    // Префикс \\.\ обязателен: без него CreateFileA не откроет COM10+.
    const std::string path = std::string("\\\\.\\") + port;

    HANDLE h = ::CreateFileA(path.c_str(), GENERIC_READ, 0, nullptr,
                             OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    // Базовую конфигурацию берём текущей (GetCommState) и меняем только
    // то, что важно для телеметрии: 8 бит, без чётности, 1 стоповый бит.
    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!::GetCommState(h, &dcb)) {
        ::CloseHandle(h);
        return false;
    }
    dcb.BaudRate = baud;
    dcb.ByteSize = 8;
    dcb.Parity   = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary  = TRUE;
    if (!::SetCommState(h, &dcb)) {
        ::CloseHandle(h);
        return false;
    }

    // Тройка таймаутов ниже означает: ReadFile возвращает управление
    // сразу же, как только вычерпал всё из очереди драйвера.
    COMMTIMEOUTS to{};
    to.ReadIntervalTimeout        = MAXDWORD;
    to.ReadTotalTimeoutConstant   = 0;
    to.ReadTotalTimeoutMultiplier = 0;
    if (!::SetCommTimeouts(h, &to)) {
        ::CloseHandle(h);
        return false;
    }

    ::SetupComm(h, kDriverQueue, kDriverQueue);
    ::PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);

    handle_ = h;
    return true;
}

void SerialReceiver::close() {
    if (handle_ != nullptr) {
        ::CloseHandle(static_cast<HANDLE>(handle_));
        handle_ = nullptr;
    }
    ready_.clear();
    scratch_.clear();
    slip_.reset();
}

int SerialReceiver::recv(std::uint8_t* buf, std::size_t cap) {
    if (handle_ == nullptr || buf == nullptr || cap == 0)
        return 0;
    HANDLE h = static_cast<HANDLE>(handle_);

    if (ready_.empty()) {
        std::uint8_t chunk[kReadChunk];
        for (;;) {
            DWORD n = 0;
            if (!::ReadFile(h, chunk, sizeof(chunk), &n, nullptr) || n == 0)
                break;
            for (DWORD i = 0; i < n; ++i) {
                if (slip_.feed(chunk[i], scratch_)) {
                    if (scratch_.size() > cap) {
                        // Кадр больше буфера вызывающего — отбрасываем.
                        // Практически недостижимо (kMaxFrame < 65536),
                        // но пропустить безопаснее, чем обрезать.
                        continue;
                    }
                    ready_.push_back(scratch_);
                }
            }
            if (n < sizeof(chunk))
                break; // очередь драйвера вычерпана
        }
    }

    if (ready_.empty())
        return 0;
    const std::size_t len = ready_.front().size();
    std::memcpy(buf, ready_.front().data(), len);
    ready_.pop_front();
    return static_cast<int>(len);
}

std::uint64_t SerialReceiver::framing_errors() const { return slip_.errors(); }

} // namespace tmc
