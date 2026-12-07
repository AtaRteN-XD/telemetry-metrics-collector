#include "cli.h"
#include "pipeline.h"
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
} // namespace

int main(int argc, char** argv) {
    ::SetConsoleOutputCP(CP_UTF8);
    using namespace tmc;

    Options opts;
    if (!parse_args(argc, argv, opts)) {
        print_usage(argv[0]);
        return 1;
    }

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

    std::signal(SIGINT, on_sigint);

    Pipeline pipe;
    std::vector<std::uint8_t> buf(65536);
    std::fprintf(stderr, "tmc: слушаю UDP-порт %u (Ctrl+C — остановить)\n", opts.port);

    while (!g_stop.load()) {
        // WSAPoll с таймаутом 500 мс: не жжём ЦП в простое и раз в полсекунды
        // выходим на проверку g_stop — Ctrl+C отрабатывает без повторов.
        WSAPOLLFD pfd{rx.fd(), POLLIN, 0};
        const int ready = ::WSAPoll(&pfd, 1, 500);
        if (ready <= 0) continue;
        const int n = rx.recv(buf.data(), buf.size());
        if (n <= 0) continue;
        Packet pkt;
        if (parse_packet(buf.data(), static_cast<std::size_t>(n), pkt)) {
            pipe.process(pkt);
        }
    }

    rx.close();
    ::WSACleanup();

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
    return 0;
}
