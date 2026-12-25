#include "tmc/csv_writer.h"
#include <chrono>
#include <ctime>

#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS
#endif

namespace tmc {

CsvWriter::~CsvWriter() { close(); }

bool CsvWriter::open(const std::string& path) {
    close();
    std::FILE* f = nullptr;
    if (fopen_s(&f, path.c_str(), "wb") != 0 || !f) return false;
    f_ = f;
    // UTF-8 BOM: Excel sees UTF-8 even on plain double-click.
    std::fputs("\xEF\xBB\xBF", f_);
    return true;
}

void CsvWriter::header(const std::vector<std::string>& columns) {
    row(columns);
}

void CsvWriter::row(const std::vector<std::string>& cells) {
    if (!f_) return;
    for (std::size_t i = 0; i < cells.size(); ++i) {
        if (i) std::fputc(';', f_);
        std::fputs(csv_escape(cells[i]).c_str(), f_);
    }
    std::fputs("\r\n", f_);
}

void CsvWriter::close() {
    if (f_) { std::fclose(f_); f_ = nullptr; }
}

std::string csv_escape(const std::string& s) {
    const bool q = s.find_first_of(";\"\r\n") != std::string::npos;
    if (!q) return s;
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += "\"\"";
        else out += c;
    }
    out += '"';
    return out;
}

std::string make_run_id() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_s(&tm, &t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "run%Y%m%d_%H%M%S", &tm);
    return buf;
}

}
