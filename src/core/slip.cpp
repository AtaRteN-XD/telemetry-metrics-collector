#include "tmc/slip.h"

namespace tmc {
namespace {
constexpr std::uint8_t kSlipEnd    = 0xC0;
constexpr std::uint8_t kSlipEsc    = 0xDB;
constexpr std::uint8_t kSlipEscEnd = 0xDC;
constexpr std::uint8_t kSlipEscEsc = 0xDD;
} // namespace

void SlipParser::reset() {
    frame_.clear();
    esc_ = false;
    frame_started_ = false;
    errors_ = 0;
}

bool SlipParser::feed(std::uint8_t b, std::vector<std::uint8_t>& out) {
    // Состояние esc_ проверяем ДО ветки END: 0xDB 0xC0 у нас — повреждение
    // (наш передатчик шлёт только 0xDB 0xDC и 0xDB 0xDD), а не конец кадра.
    if (esc_) {
        esc_ = false;
        if (b == kSlipEscEnd)      frame_.push_back(kSlipEnd);
        else if (b == kSlipEscEsc) frame_.push_back(kSlipEsc);
        else {
            // Обрезанный или недопустимый escape — повреждение кадра:
            // отбрасываем накопленное и ждём следующий END.
            ++errors_;
            frame_.clear();
            frame_started_ = false;
        }
        return false;
    }

    if (b == kSlipEnd) {
        // out меняется только при доставке кадра; пустые END — разделители.
        const bool delivered = frame_started_ && !frame_.empty();
        if (delivered)
            out.swap(frame_);   // out <- кадр, frame_ <- старое содержимое out
        frame_.clear();         // стирает и остаток кадра, и старый out при swap
        esc_ = false;
        frame_started_ = true;
        return delivered;
    }

    // Мусор до первого END не накапливаем.
    if (!frame_started_)
        return false;

    if (b == kSlipEsc) {
        esc_ = true;
        return false;
    }

    if (frame_.size() >= kMaxFrame) {
        // Кадр длиннее любого разумного пакета телеметрии — мусор.
        // Перестаём копить до ближайшего END.
        ++errors_;
        frame_.clear();
        frame_started_ = false;
        return false;
    }

    frame_.push_back(b);
    return false;
}

} // namespace tmc
