#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace elso {

using Quantity = std::int64_t;
using Cents = std::int64_t;

struct Supply {
    std::string id;
    std::string location;
    std::string item;
    Quantity quantity{};
    double latitude{};
    double longitude{};
};

struct Demand {
    std::string id;
    std::string location;
    std::string item;
    Quantity quantity{};
    int priority{};
    double latitude{};
    double longitude{};
};

struct Config {
    double cost_per_km{1.0};
    double shortage_penalty_per_priority{1000.0};
};

struct Allocation {
    std::string supply_id;
    std::string demand_id;
    std::string item;
    Quantity quantity{};
    double distance_km{};
    Cents transport_cost{};
};

struct DemandFulfillment {
    std::string demand_id;
    std::string location;
    std::string item;
    Quantity requested{};
    Quantity delivered{};
    Quantity unmet{};
    int priority{};
    Cents shortage_penalty{};
};

struct PlanningResult {
    std::vector<Allocation> allocations;
    std::vector<DemandFulfillment> fulfillment;
    Quantity total_requested{};
    Quantity total_available{};
    Quantity total_delivered{};
    Quantity total_unmet{};
    Cents transport_cost{};
    Cents shortage_penalty_cost{};
    Cents total_cost{};
};

std::vector<Supply> load_supplies(const std::filesystem::path& path);
std::vector<Demand> load_demands(const std::filesystem::path& path);
double haversine_km(double latitude_a, double longitude_a,
                    double latitude_b, double longitude_b);
PlanningResult optimize(const std::vector<Supply>& supplies,
                        const std::vector<Demand>& demands,
                        const Config& config = {});
void write_result(const PlanningResult& result, const Config& config,
                  const std::filesystem::path& output_directory);
void validate_output_paths(const std::vector<std::filesystem::path>& input_files,
                           const std::filesystem::path& output_directory);

}  // namespace elso
