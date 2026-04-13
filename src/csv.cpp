#include "iita/csv.hpp"

#include <fstream>
#include <stdexcept>

namespace iita {
namespace {

std::vector<std::string> split_csv_line(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool quoted = false;
    for (char ch : line) {
        if (ch == '"') {
            quoted = !quoted;
        } else if (ch == ',' && !quoted) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur.push_back(ch);
        }
    }
    out.push_back(cur);
    return out;
}

}  // namespace

CsvTable read_csv(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("Failed to open csv: " + path);
    }
    CsvTable table;
    std::string line;
    if (std::getline(in, line)) {
        table.header = split_csv_line(line);
    }
    while (std::getline(in, line)) {
        if (!line.empty()) {
            table.rows.push_back({split_csv_line(line)});
        }
    }
    return table;
}

}  // namespace iita
