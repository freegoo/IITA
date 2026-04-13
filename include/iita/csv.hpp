#pragma once

#include <string>
#include <vector>

namespace iita {

struct CsvRow {
    std::vector<std::string> values;
};

struct CsvTable {
    std::vector<std::string> header;
    std::vector<CsvRow> rows;
};

CsvTable read_csv(const std::string& path);

}  // namespace iita
