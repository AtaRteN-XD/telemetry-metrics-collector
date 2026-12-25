#include "cli.h"
#include "pipeline.h"
#include "tmc/csv_writer.h"
#include "tmc/serial_receiver.h"
#include "tmc/udp_receiver.h"

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

namespace {
std::atomic<bool> g_stop{false};

// Ctrl+C через SetConsoleCtrlHandler, а не std::signal: на Windows это
// канонический способ, работает и в обычной консоли, и в терминалах IDE,
// и не зависит от капризов CRT. Первый Ctrl+C только ставит флаг — сводка
// печатается в main(). Повторный Ctrl+C убьёт процесс без сводки.
BOOL WINAPI on_console_ctrl(DWORD type) {
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT) {
        g_stop.store(true);
        return TRUE;
    }
    return FALSE;
}

// Общая точка обработки валидного пакета. Канал передаётся явно: статистика
// ведётся отдельно для UDP и serial, смешивать их счётчики нельзя.
// Формат пакета фиксирован в docs/protocol.md; расширять его нужно только
// в packet.h.
void handle_packet(tmc::Pipeline& pipe, tmc::Channel ch,
                   const std::uint8_t* data, std::size_t len) {
    tmc::Packet pkt;
    if (!tmc::parse_packet(data, len, pkt))
        return;
    pipe.process(pkt, ch);
}

// Момент завершения прогона для CSV и консоли — из одних и тех же часов.
std::string now_iso() {
    const std::time_t t = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    std::tm tm{};
    localtime_s(&tm, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%S", &tm);
    return buf;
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

    // --- CSV-экспорт (v0.3): по желанию, ключ --output DIR ---
    // run_id один на прогон; тройка файлов packets/summary/meta появится
    // по мере развития, сейчас пишем summary — то же, что консольная сводка.
    const std::string run_id = make_run_id();
    CsvWriter csv;
    if (!opts.output.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(opts.output, ec);
        if (ec) {
            std::fprintf(stderr, "tmc: не удалось создать директорию %s (%s)\n",
                         opts.output.c_str(), ec.message().c_str());
            return 2;
        }
        const std::string path = opts.output + "\\" + run_id + "_summary.csv";
        if (!csv.open(path)) {
            std::fprintf(stderr, "tmc: не удалось открыть %s\n", path.c_str());
            return 2;
        }
        csv.header({"run_id", "finished_at", "channel", "node_id",
                    "recv", "lost", "loss_pct", "dups", "slip_frame_err"});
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

    if (!::SetConsoleCtrlHandler(on_console_ctrl, TRUE)) {
        std::fprintf(stderr, "tmc: SetConsoleCtrlHandler failed (%d)\n",
                     ::GetLastError());
        ser.close();
        rx.close();
        ::WSACleanup();
        return 2;
    }

    Pipeline pipe;
    std::vector<std::uint8_t> buf(65536);
    if (ser.is_open()) {
        std::fprintf(stderr, "tmc: слушаю UDP %u + %s @ %u (Ctrl+C — остановить)\n",
                     opts.port, opts.serial_port.c_str(), opts.serial_baud);
    } else {
        std::fprintf(stderr, "tmc: слушаю UDP-порт %u (Ctrl+C — остановить)\n", opts.port);
    }
    if (!opts.output.empty())
        std::fprintf(stderr, "tmc: CSV пишу в %s (прогон %s)\n",
                     opts.output.c_str(), run_id.c_str());
    if (opts.duration_sec > 0)
        std::fprintf(stderr, "tmc: окно измерения %d с — сводка напечатается автоматически\n",
                     opts.duration_sec);

    // Дедлайн окна измерения: 0 = работать до Ctrl+C.
    const auto deadline = std::chrono::steady_clock::now() +
                          std::chrono::seconds(opts.duration_sec);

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
                handle_packet(pipe, Channel::Udp, buf.data(), static_cast<std::size_t>(n));
            }
        }

        // Телеметрия по serial — вычерпываем все собранные кадры.
        if (ser.is_open()) {
            for (;;) {
                const int n = ser.recv(buf.data(), buf.size());
                if (n <= 0)
                    break;
                handle_packet(pipe, Channel::Serial, buf.data(), static_cast<std::size_t>(n));
            }
        }

        // Окно измерения истекло — выходим и печатаем сводку сами.
        if (opts.duration_sec > 0 &&
            std::chrono::steady_clock::now() >= deadline)
            break;
    }

    ser.close();
    rx.close();
    ::WSACleanup();

    if (opts.duration_sec > 0 && !g_stop.load())
        std::fprintf(stderr, "tmc: окно измерения (%d с) истекло\n", opts.duration_sec);

    const std::uint64_t frame_err = ser.framing_errors();
    const std::string finished_at = now_iso();

    // Стабильный порядок вывода: udp перед serial, узлы по возрастанию id —
    // иначе unordered_map каждый раз даст строки в новом порядке.
    std::vector<const NodeStats*> rows;
    rows.reserve(pipe.nodes().size());
    for (const auto& [k, st] : pipe.nodes())
        rows.push_back(&st);
    std::sort(rows.begin(), rows.end(), [](const NodeStats* a, const NodeStats* b) {
        if (a->channel != b->channel)
            return static_cast<int>(a->channel) < static_cast<int>(b->channel);
        return a->node_id < b->node_id;
    });

    std::printf("\nСводка (%llu пакетов всего):\n",
                static_cast<unsigned long long>(pipe.total_packets()));
    for (Channel ch : {Channel::Udp, Channel::Serial}) {
        // Секция канала печатается, только если по нему что-то приходило:
        // пустые блоки в сводке и CSV только шумят.
        const bool any = std::any_of(rows.begin(), rows.end(),
            [ch](const NodeStats* s) { return s->channel == ch; });
        if (!any)
            continue;

        std::printf("== %s ==\n", channel_name(ch));
        std::printf("%-6s %-10s %-8s %-8s %-10s\n",
                    "node", "recv", "lost", "loss%", "dups");
        for (const NodeStats* st : rows) {
            if (st->channel != ch)
                continue;
            // Доля потерь с той же точностью, что в консоли, — чтобы файл
            // и экран не расходились даже в округлении.
            char loss_buf[32];
            std::snprintf(loss_buf, sizeof(loss_buf), "%.2f", st->loss_pct());

            std::printf("%-6u %-10llu %-8llu %-8.2f %-10llu\n",
                        st->node_id,
                        static_cast<unsigned long long>(st->received),
                        static_cast<unsigned long long>(st->lost()),
                        st->loss_pct(),
                        static_cast<unsigned long long>(st->duplicates));

            // CSV: одна строка на пару (канал, узел). slip_frame_err —
            // счётчик serial-канала, для строк UDP он всегда 0.
            if (csv.is_open()) {
                csv.row({run_id, finished_at, channel_name(ch),
                         std::to_string(st->node_id),
                         std::to_string(st->received),
                         std::to_string(st->lost()),
                         loss_buf,
                         std::to_string(st->duplicates),
                         std::to_string(ch == Channel::Serial ? frame_err : 0)});
            }
        }
    }
    if (frame_err != 0) {
        std::printf("ошибок кадрирования SLIP: %llu (артефакты линии, не потери канала)\n",
                    static_cast<unsigned long long>(frame_err));
    }

    csv.close();
    return 0;
}
