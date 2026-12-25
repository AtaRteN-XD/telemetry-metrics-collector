#include "tmc/packet.h"
#include "tmc/stats.h"
#include "pipeline.h"
#include "cli.h"

#include <windows.h>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond, msg) do { \
    if (!(cond)) { std::printf("FAIL: %s\n", msg); ++failures; } \
    else { std::printf("ok:   %s\n", msg); } \
} while (0)

tmc::Packet make_pkt(std::uint16_t node, std::uint32_t seq, std::size_t plen = 8) {
    tmc::Packet p;
    p.node_id = node; p.seq = seq; p.timestamp_us = 1000ull * seq;
    p.payload.assign(plen, 0xAB);
    return p;
}
} // namespace

int main() {
    using namespace tmc;
    SetConsoleOutputCP(CP_UTF8);

    // 1. Roundtrip: build -> parse сохраняет все поля
    {
        Packet src = make_pkt(7, 42, 16);
        auto bytes = build_packet(src);
        Packet dst;
        CHECK(bytes.size() == kHeaderSize + 16, "roundtrip: размер байтов верен");
        CHECK(parse_packet(bytes.data(), bytes.size(), dst), "roundtrip: парсинг успешен");
        CHECK(dst.node_id == 7 && dst.seq == 42 && dst.timestamp_us == 42000,
              "roundtrip: поля сохранены");
        CHECK(dst.payload.size() == 16 && dst.payload[0] == 0xAB,
              "roundtrip: payload сохранён");
    }

    // 2. Чужой magic — отказ
    {
        Packet p = make_pkt(1, 0, 4);
        auto bytes = build_packet(p);
        bytes[0] = 'X';
        Packet out;
        CHECK(!parse_packet(bytes.data(), bytes.size(), out), "чужой magic отклонён");
    }

    // 3. Короткий буфер — отказ
    {
        Packet out;
        std::uint8_t tiny[10] = {};
        CHECK(!parse_packet(tiny, sizeof(tiny), out), "короткий буфер отклонён");
    }

    // 4. Лишний хвост — принимаем, payload не искажён
    {
        Packet p = make_pkt(2, 5, 4);
        auto bytes = build_packet(p);
        bytes.push_back(0xEE);
        Packet out;
        CHECK(parse_packet(bytes.data(), bytes.size(), out), "лишний хвост принят");
        CHECK(out.payload.size() == 4, "payload при лишнем хвосте не искажён");
    }

    // 5. payload_len больше лимита — отказ
    {
        Packet p = make_pkt(2, 5, 0);
        auto bytes = build_packet(p);
        bytes[18] = 0xFF; bytes[19] = 0xFF; bytes[20] = 0xFF; bytes[21] = 0x7F;
        Packet out;
        CHECK(!parse_packet(bytes.data(), bytes.size(), out),
              "payload_len > kMaxPayload отклонён");
    }

    // 6. Уэлфорд: 1..5, среднее 3, выборочное СКО = sqrt(2.5)
    {
        RunningStats s;
        for (int x = 1; x <= 5; ++x) s.add(x);
        CHECK(s.count() == 5, "Уэлфорд: count=5");
        CHECK(std::fabs(s.mean() - 3.0) < 1e-9, "Уэлфорд: mean=3");
        CHECK(std::fabs(s.stddev() - std::sqrt(2.5)) < 1e-9, "Уэлфорд: stddev=sqrt(2.5)");
        RunningStats one; one.add(10.0);
        CHECK(one.stddev() == 0.0, "Уэлфорд: одно значение -> stddev=0");
    }

    // 7. Потери и дубли: seq 0..19, пропущены 5 и 9, дубль 13
    {
        Pipeline pipe;
        for (std::uint32_t seq = 0; seq < 20; ++seq) {
            if (seq == 5 || seq == 9) continue;
            pipe.process(make_pkt(7, seq), tmc::Channel::Udp);
            if (seq == 13) pipe.process(make_pkt(7, seq), tmc::Channel::Udp); // дубль
        }
        const auto& st = pipe.nodes().at(7);
        CHECK(st.received == 19, "потери: received=19 (18 уникальных + 1 дубль)");
        CHECK(st.lost() == 2, "потери: lost=2 (5 и 9)");
        CHECK(st.duplicates == 1, "потери: дубликат 13 учтён отдельно");
        CHECK(std::fabs(st.loss_pct() - 100.0 * 2.0 / 21.0) < 1e-9,
              "потери: loss% = 2 из 21 ожидаемых");
    }

    // 8. Перезапуск отправителя: seq сбросился — потери не раздулись
    {
        Pipeline pipe;
        pipe.process(make_pkt(3, 100), tmc::Channel::Udp);
        pipe.process(make_pkt(3, 101), tmc::Channel::Udp);
        pipe.process(make_pkt(3, 0), tmc::Channel::Udp); // отправитель перезапустился
        const auto& st = pipe.nodes().at(3);
        CHECK(st.lost() == 0, "перезапуск: потерь не насчитано");
        CHECK(st.duplicates >= 1, "перезапуск: сброс отмечен как дубль/сброс");
    }

    // 9. Граница переполнения seq
    {
        Pipeline pipe;
        pipe.process(make_pkt(4, 0xFFFFFFFEu), tmc::Channel::Udp);
        pipe.process(make_pkt(4, 0xFFFFFFFFu), tmc::Channel::Udp);
        pipe.process(make_pkt(4, 0), tmc::Channel::Udp); // после wrap
        const auto& st = pipe.nodes().at(4);
        CHECK(st.lost() == 0, "wrap seq: без ложных потерь");
    }

    // 10. Два узла не мешают друг другу
    {
        Pipeline pipe;
        pipe.process(make_pkt(1, 0), tmc::Channel::Udp);
        pipe.process(make_pkt(2, 0), tmc::Channel::Udp);
        pipe.process(make_pkt(1, 2), tmc::Channel::Udp); // пропущен seq=1 у узла 1
        CHECK(pipe.nodes().at(2).lost() == 0, "два узла: у узла 2 потерь нет");
        CHECK(pipe.nodes().at(1).lost() == 1, "два узла: у узла 1 lost=1");
    }

    // 11. CLI-парсер
    {
        const char* av[] = {"tmc", "--port", "9999", "--output", "a.csv", "--duration", "10"};
        Options o;
        CHECK(parse_args(7, const_cast<char**>(av), o), "CLI: корректные аргументы");
        CHECK(o.port == 9999 && o.output == "a.csv" && o.duration_sec == 10,
              "CLI: значения разобраны");
        const char* bad[] = {"tmc", "--port"};
        Options o2;
        CHECK(!parse_args(2, const_cast<char**>(bad), o2), "CLI: аргумент без значения отклонён");
    }

    if (failures == 0) {
        std::printf("\nВСЕ ТЕСТЫ ПРОШЛИ\n");
        return 0;
    }
    std::printf("\nПровалено проверок: %d\n", failures);
    return 1;
}
