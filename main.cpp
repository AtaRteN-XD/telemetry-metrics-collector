#include "cli.h"
#include "pipeline.h"
#include "tmc/serial_receiver.h"
#include "tmc/udp_receiver.h"

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <atomic>
#include <csignal>
#include <cstdio>
#include <vector>

namespace {
std::atomic<bool> g_stop{false};
void on_sigint(int) { g_stop.store(true); }

// Общая точка обработки валидного пакета: в pipeline попадают данные обоих
// каналов — serial (телеметрия) и UDP (логи синхронизации). Формат пакета
// фиксирован в docs/protocol.md; расширять его нужно только в packet.h.
void handle_packet(tmc::Pipeline& pipe, const std::uint8_t* data, std::size_t len) {
    tmc::Packet pkt;
    if (!tmc::parse_packet(data, len, pkt))
        return;
    pipe.process(pkt);
}
} // namespace

int main(int argc, char** argv) {
    ::SetConsoleOutputCP(CP_UTF8);
    using namespace tmc;

    Options opts;
    if (!parse_args(argc, argv, opts)) {
        print_usage(argv[0]);
        return 1;
    }

    // --- Канал 1: UDP, логи синхронизации (1 Гц) ---
    WSADATA wsa;
    if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::fprintf(stderr, "tmc: WSAStartup failed (%d)\n", ::WSAGetLastError());
        return 2;
    }

    UdpReceiver rx;
    if (!rx.open(opts.port)) {
        std::fprintf(stderr, "tmc: не удалось открыть UDP-порт %u (WSA error %d)\n",
                     opts.port, ::WSAGetLastError());
        ::WSACleanup();
        return 2;
    }

    // --- Канал 2: serial, поток телеметрии (опционально) ---
    SerialReceiver ser;
    if (!opts.serial_port.empty()) {
        if (!ser.open(opts.serial_port.c_str(), opts.serial_baud)) {
            std::fprintf(stderr, "tmc: не удалось открыть %s (скорость %u)\n",
                         opts.serial_port.c_str(), opts.serial_baud);
            rx.close();
            ::WSACleanup();
            return 2;
        }
    }

    std::signal(SIGINT, on_sigint);

    Pipeline pipe;
    std::vector<std::uint8_t> buf(65536);
    if (ser.is_open()) {
        std::fprintf(stderr, "tmc: слушаю UDP %u + %s @ %u (Ctrl+C — остановить)\n",
                     opts.port, opts.serial_port.c_str(), opts.serial_baud);
    } else {
        std::fprintf(stderr, "tmc: слушаю UDP-порт %u (Ctrl+C — остановить)\n", opts.port);
    }

    while (!g_stop.load()) {
        // При активном serial таймаут опроса короче: за 500 мс на 115200 бод
        // приходит ~5,7 КБ — иначе растёт очередь драйвера порта.
        const int poll_ms = ser.is_open() ? 50 : 500;

        WSAPOLLFD pfd{rx.fd(), POLLIN, 0};
        const int ready = ::WSAPoll(&pfd, 1, poll_ms);
        if (ready > 0) {
            // Вычерпываем все датаграммы, накопившиеся в сокете.
            for (;;) {
                const int n = rx.recv(buf.data(), buf.size());
                if (n <= 0)
                    break;
                handle_packet(pipe, buf.data(), static_cast<std::size_t>(n));
            }
        }

        // Телеметрия по serial — вычерпываем все собранные кадры.
        if (ser.is_open()) {
            for (;;) {
                const int n = ser.recv(buf.data(), buf.size());
                if (n <= 0)
                    break;
                handle_packet(pipe, buf.data(), static_cast<std::size_t>(n));
            }
        }
    }

    ser.close();
    rx.close();
    ::WSACleanup();

    const std::uint64_t frame_err = ser.framing_errors();

    std::printf("\nСводка (%llu пакетов всего):\n",
                static_cast<unsigned long long>(pipe.total_packets()));
    std::printf("%-6s %-10s %-8s %-8s %-10s\n",
                "node", "recv", "lost", "loss%", "dups");
    for (const auto& [id, st] : pipe.nodes()) {
        std::printf("%-6u %-10llu %-8llu %-8.2f %-10llu\n",
                    st.node_id,
                    static_cast<unsigned long long>(st.received),
                    static_cast<unsigned long long>(st.lost()),
                    st.loss_pct(),
                    static_cast<unsigned long long>(st.duplicates));
    }
    if (frame_err != 0) {
        std::printf("ошибок кадрирования SLIP: %llu (артефакты линии, не потери канала)\n",
                    static_cast<unsigned long long>(frame_err));
    }
    return 0;
}
