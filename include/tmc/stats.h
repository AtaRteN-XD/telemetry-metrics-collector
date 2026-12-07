#pragma once
#include <cstdint>
#include <cmath>

namespace tmc {

// Онлайн-статистика по алгоритму Уэлфорда: численно устойчивый подсчёт
// среднего и дисперсии без накопления массива значений.
class RunningStats {
public:
    void add(double x) {
        ++n_;
        const double d = x - mean_;
        mean_ += d / static_cast<double>(n_);
        m2_ += d * (x - mean_);
    }
    std::uint64_t count() const { return n_; }
    double mean() const { return mean_; }
    // Выборочное СКО (n-1); при n<2 возвращает 0.
    double stddev() const {
        return n_ > 1 ? std::sqrt(m2_ / static_cast<double>(n_ - 1)) : 0.0;
    }

private:
    std::uint64_t n_ = 0;
    double mean_ = 0.0;
    double m2_ = 0.0;
};

} // namespace tmc
