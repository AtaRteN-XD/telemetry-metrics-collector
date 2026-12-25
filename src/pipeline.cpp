#include "pipeline.h"

namespace tmc {

void Pipeline::process(const Packet& pkt, Channel ch) {
    ++total_;
    auto& st = nodes_[key(ch, pkt.node_id)];
    st.channel = ch;
    st.node_id = pkt.node_id;
    st.bytes += kHeaderSize + pkt.payload.size();

    if (!st.has_last) {
        // Первый пакет узла: не знаем, стартовал ли отправитель с нуля.
        st.has_last = true;
        st.next_expected = pkt.seq + 1;
        ++st.received;
        return;
    }
    if (pkt.seq < st.next_expected) {
        // Дубль или перезапуск отправителя (seq сбросился назад):
        // потери не насчитываем, только отмечаем.
        ++st.duplicates;
        ++st.received;
        return;
    }
    // Все номера в диапазоне [next_expected, seq) считаем потерянными.
    st.lost_ += pkt.seq - st.next_expected;
    st.next_expected = pkt.seq + 1;
    ++st.received;
}

} // namespace tmc
