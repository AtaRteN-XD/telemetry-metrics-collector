#include "tmc/udp_receiver.h"

namespace tmc {

bool UdpReceiver::open(std::uint16_t port) {
    WSADATA wsa;
    if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    wsa_up_ = true;

    fd_ = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd_ == INVALID_SOCKET) return false;

    DWORD bufsize = 1024 * 1024;
    ::setsockopt(fd_, SOL_SOCKET, SO_RCVBUF,
                 reinterpret_cast<const char*>(&bufsize), sizeof(bufsize));
    BOOL reuse = TRUE;
    ::setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR,
                 reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = ::htons(port);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (::bind(fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        ::closesocket(fd_);
        fd_ = INVALID_SOCKET;
        return false;
    }
    // Неблокирующий режим: recv без данных возвращает ошибку, а не засыпает.
    // Без этого drain-цикл в main() зависает на втором recv.
    u_long mode = 1;
    ::ioctlsocket(fd_, FIONBIO, &mode);
    return true;
}

void UdpReceiver::close() {
    if (fd_ != INVALID_SOCKET) {
        ::closesocket(fd_);
        fd_ = INVALID_SOCKET;
    }
    if (wsa_up_) {
        ::WSACleanup();
        wsa_up_ = false;
    }
}

int UdpReceiver::recv(std::uint8_t* buf, std::size_t cap) {
    sockaddr_in from{};
    int fromlen = static_cast<int>(sizeof(from));
    const int n = ::recvfrom(fd_, reinterpret_cast<char*>(buf),
                             static_cast<int>(cap), 0,
                             reinterpret_cast<sockaddr*>(&from), &fromlen);
    return n;
}

} // namespace tmc
