#pragma once
#include "tmc/packet.h"
#include <cstdint>
#include <unordered_map>

namespace tmc {

// Статистика по одному узлу. Учёт потерь — по sequence number:
// монотонный next_expected переживает дубли и перезапуск отправителя,
// не раздувая счётчик потерь.
struct NodeStats {
    std::uint16_t node_id = 0;
    std::uint64_t received = 0;     // все валидные пакеты, включая дубли
    std::uint64_t lost_ = 0;
    std::uint64_t duplicates = 0;   // seq ниже ожидаемого
    std::uint64_t bytes = 0;
    bool has_last = false;
    std::uint32_t next_expected = 0;

    std::uint64_t lost() const { return lost_; }
    std::uint64_t expected_total() const { return received + lost_; }
    double loss_pct() const {
        return expected_total() > 0
            ? 100.0 * static_cast<double>(lost_) / static_cast<double>(expected_total())
            : 0.0;
    }
};

class Pipeline {
public:
    void process(const Packet& pkt);
    const std::unordered_map<std::uint16_t, NodeStats>& nodes() const { return nodes_; }
    std::uint64_t total_packets() const { return total_; }

private:
    std::unordered_map<std::uint16_t, NodeStats> nodes_;
    std::uint64_t total_ = 0;
};

} // namespace tmc
