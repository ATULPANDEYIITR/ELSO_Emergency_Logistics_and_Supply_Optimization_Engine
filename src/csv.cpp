#include "elso/engine.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

namespace elso {
namespace {

constexpr Quantity kMaximumQuantity = 1'000'000'000;
constexpr std::size_t kMaximumRows = 10'000;
constexpr std::uintmax_t kMaximumFileBytes = 64U * 1024U * 1024U;

std::string trim(std::string value) {
    const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char c) {
        return std::isspace(c) != 0;
    });
    const auto last = std::find_if_not(value.rbegin(), value.rend(), [](unsigned char c) {
        return std::isspace(c) != 0;
    }).base();
    if (first >= last) {
        return {};
    }
    return std::string(first, last);
}

std::vector<std::vector<std::string>> parse_csv(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("cannot open CSV file: " + path.string());
    }

    std::error_code size_error;
    const std::uintmax_t file_bytes = std::filesystem::file_size(path, size_error);
    if (!size_error && file_bytes > kMaximumFileBytes) {
        throw std::runtime_error(path.string() + ": exceeds the maximum CSV file size of 64 MiB");
    }

    const std::string content((std::istreambuf_iterator<char>(input)),
                              std::istreambuf_iterator<char>());
    std::vector<std::vector<std::string>> rows;
    std::vector<std::string> row;
    std::string field;
    bool in_quotes = false;
    bool quote_closed = false;
    bool field_was_quoted = false;

    for (std::size_t index = 0; index < content.size(); ++index) {
        const char character = content[index];
        if (in_quotes) {
            if (character == '"') {
                if (index + 1 < content.size() && content[index + 1] == '"') {
                    field.push_back('"');
                    ++index;
                } else {
                    in_quotes = false;
                    quote_closed = true;
                }
            } else {
                field.push_back(character);
            }
            continue;
        }

        if (quote_closed && character != ',' && character != '\n' && character != '\r' &&
            std::isspace(static_cast<unsigned char>(character)) == 0) {
            throw std::runtime_error(path.string() + ": invalid character after a quoted CSV field");
        }

        if (character == '"') {
            if (!field.empty() || quote_closed) {
                throw std::runtime_error(path.string() + ": quote found inside an unquoted CSV field");
            }
            in_quotes = true;
            field_was_quoted = true;
        } else if (character == ',') {
            row.push_back(field_was_quoted ? field : trim(field));
            field.clear();
            quote_closed = false;
            field_was_quoted = false;
        } else if (character == '\n' || character == '\r') {
            if (character == '\r' && index + 1 < content.size() && content[index + 1] == '\n') {
                ++index;
            }
            row.push_back(field_was_quoted ? field : trim(field));
            field.clear();
            quote_closed = false;
            field_was_quoted = false;
            if (!(row.size() == 1 && row.front().empty())) {
                rows.push_back(std::move(row));
            }
            row.clear();
        } else if (quote_closed) {
            // Whitespace after a closing quote is ignored.
        } else {
            field.push_back(character);
        }
    }

    if (in_quotes) {
        throw std::runtime_error(path.string() + ": unterminated quoted CSV field");
    }
    if (!field.empty() || !row.empty() || quote_closed) {
        row.push_back(field_was_quoted ? field : trim(field));
        rows.push_back(std::move(row));
    }
    if (rows.empty()) {
        throw std::runtime_error(path.string() + ": CSV file is empty");
    }
    if (!rows.front().empty() && rows.front().front().size() >= 3 &&
        rows.front().front().compare(0, 3, "\xEF\xBB\xBF") == 0) {
        rows.front().front().erase(0, 3);
    }
    if (rows.size() - 1 > kMaximumRows) {
        throw std::runtime_error(path.string() + ": exceeds the maximum of 10000 data rows");
    }
    return rows;
}

std::unordered_map<std::string, std::size_t> header_map(
    const std::vector<std::string>& headers, const std::vector<std::string>& required,
    const std::filesystem::path& path) {
    std::unordered_map<std::string, std::size_t> indices;
    for (std::size_t index = 0; index < headers.size(); ++index) {
        if (headers[index].empty()) {
            throw std::runtime_error(path.string() + ": header names cannot be empty");
        }
        if (!indices.emplace(headers[index], index).second) {
            throw std::runtime_error(path.string() + ": duplicate header: " + headers[index]);
        }
    }
    for (const auto& name : required) {
        if (indices.find(name) == indices.end()) {
            throw std::runtime_error(path.string() + ": missing required column: " + name);
        }
    }
    return indices;
}

const std::string& cell(const std::vector<std::string>& row,
                        const std::unordered_map<std::string, std::size_t>& headers,
                        const std::string& name, const std::filesystem::path& path,
                        std::size_t line) {
    const std::size_t index = headers.at(name);
    if (index >= row.size()) {
        throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                 ": missing value for column " + name);
    }
    return row[index];
}

Quantity parse_quantity(const std::string& value, const std::filesystem::path& path,
                        std::size_t line, const std::string& column) {
    try {
        const std::string normalized = trim(value);
        std::size_t consumed = 0;
        const long long parsed = std::stoll(normalized, &consumed);
        if (consumed != normalized.size() || parsed <= 0 || parsed > kMaximumQuantity) {
            throw std::invalid_argument("range");
        }
        return static_cast<Quantity>(parsed);
    } catch (const std::exception&) {
        throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                 ": " + column + " must be an integer from 1 to 1000000000");
    }
}

double parse_coordinate(const std::string& value, const std::filesystem::path& path,
                        std::size_t line, const std::string& column, double minimum,
                        double maximum) {
    try {
        const std::string normalized = trim(value);
        std::size_t consumed = 0;
        const double parsed = std::stod(normalized, &consumed);
        if (consumed != normalized.size() || !std::isfinite(parsed) || parsed < minimum ||
            parsed > maximum) {
            throw std::invalid_argument("range");
        }
        return parsed;
    } catch (const std::exception&) {
        throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                 ": " + column + " must be between " +
                                 std::to_string(minimum) + " and " + std::to_string(maximum));
    }
}

void require_text(const std::string& value, const std::filesystem::path& path,
                  std::size_t line, const std::string& column) {
    if (trim(value).empty()) {
        throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                 ": " + column + " cannot be empty");
    }
}

}  // namespace

std::vector<Supply> load_supplies(const std::filesystem::path& path) {
    const auto rows = parse_csv(path);
    const auto headers = header_map(rows.front(),
                                    {"supply_id", "location", "item", "quantity",
                                     "latitude", "longitude"}, path);
    std::vector<Supply> supplies;
    std::unordered_set<std::string> identifiers;
    supplies.reserve(rows.size() - 1);

    for (std::size_t index = 1; index < rows.size(); ++index) {
        const auto& row = rows[index];
        if (row.size() == 1 && row.front().empty()) {
            continue;
        }
        const std::size_t line = index + 1;
        if (row.size() != rows.front().size()) {
            throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                     ": number of fields does not match the header");
        }
        Supply supply;
        supply.id = cell(row, headers, "supply_id", path, line);
        supply.location = cell(row, headers, "location", path, line);
        supply.item = cell(row, headers, "item", path, line);
        require_text(supply.id, path, line, "supply_id");
        require_text(supply.location, path, line, "location");
        require_text(supply.item, path, line, "item");
        if (!identifiers.insert(supply.id).second) {
            throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                     ": duplicate supply_id: " + supply.id);
        }
        supply.quantity = parse_quantity(cell(row, headers, "quantity", path, line),
                                         path, line, "quantity");
        supply.latitude = parse_coordinate(cell(row, headers, "latitude", path, line),
                                           path, line, "latitude", -90.0, 90.0);
        supply.longitude = parse_coordinate(cell(row, headers, "longitude", path, line),
                                            path, line, "longitude", -180.0, 180.0);
        supplies.push_back(std::move(supply));
    }
    return supplies;
}

std::vector<Demand> load_demands(const std::filesystem::path& path) {
    const auto rows = parse_csv(path);
    const auto headers = header_map(rows.front(),
                                    {"demand_id", "location", "item", "quantity",
                                     "priority", "latitude", "longitude"}, path);
    std::vector<Demand> demands;
    std::unordered_set<std::string> identifiers;
    demands.reserve(rows.size() - 1);

    for (std::size_t index = 1; index < rows.size(); ++index) {
        const auto& row = rows[index];
        if (row.size() == 1 && row.front().empty()) {
            continue;
        }
        const std::size_t line = index + 1;
        if (row.size() != rows.front().size()) {
            throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                     ": number of fields does not match the header");
        }
        Demand demand;
        demand.id = cell(row, headers, "demand_id", path, line);
        demand.location = cell(row, headers, "location", path, line);
        demand.item = cell(row, headers, "item", path, line);
        require_text(demand.id, path, line, "demand_id");
        require_text(demand.location, path, line, "location");
        require_text(demand.item, path, line, "item");
        if (!identifiers.insert(demand.id).second) {
            throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                     ": duplicate demand_id: " + demand.id);
        }
        demand.quantity = parse_quantity(cell(row, headers, "quantity", path, line),
                                         path, line, "quantity");
        try {
            const std::string priority = trim(cell(row, headers, "priority", path, line));
            std::size_t consumed = 0;
            demand.priority = std::stoi(priority, &consumed);
            if (consumed != priority.size() || demand.priority < 1 || demand.priority > 5) {
                throw std::invalid_argument("range");
            }
        } catch (const std::exception&) {
            throw std::runtime_error(path.string() + ": row " + std::to_string(line) +
                                     ": priority must be an integer from 1 to 5");
        }
        demand.latitude = parse_coordinate(cell(row, headers, "latitude", path, line),
                                           path, line, "latitude", -90.0, 90.0);
        demand.longitude = parse_coordinate(cell(row, headers, "longitude", path, line),
                                            path, line, "longitude", -180.0, 180.0);
        demands.push_back(std::move(demand));
    }
    return demands;
}

}  // namespace elso
