#pragma once
#include <cstdio>
#include <string>
#include <vector>

namespace tmc {

class CsvWriter {
  public:
    CsvWriter() = default;
    ~CsvWriter();
    CsvWriter(const CsvWriter&) = delete;
    CsvWriter& operator=(const CsvWriter&) = delete;

    bool open(const std::string& path); // wb + BOM
    void header(const std::vector<std::string>& columns);
    void row(const std::vector<std::string>& cells);
    void close();
    bool is_open() const { return f_ != nullptr; }

  private:
    std::FILE* f_ = nullptr;
};

std::string csv_escape(const std::string& s);
std::string make_run_id(); // run20261225_174000

} // namespace tmc
