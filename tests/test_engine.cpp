#include "elso/engine.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

std::filesystem::path temporary_directory() {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() / ("elso-tests-" + std::to_string(stamp));
}

void test_haversine_distance() {
    const double same_point = elso::haversine_km(28.6139, 77.2090, 28.6139, 77.2090);
    require(same_point < 0.000001, "distance between identical coordinates must be zero");
    const double one_degree = elso::haversine_km(0.0, 0.0, 1.0, 0.0);
    require(one_degree > 111.0 && one_degree < 112.0,
            "one degree of latitude should be approximately 111.2 km");
}

void test_high_priority_demand_is_preferred() {
    const std::vector<elso::Supply> supplies{{"S1", "Depot", "water", 1, 0.0, 0.0}};
    const std::vector<elso::Demand> demands{
        {"D-HIGH", "Remote clinic", "water", 1, 5, 0.5, 0.0},
        {"D-LOW", "Depot shelter", "water", 1, 1, 0.0, 0.0}
    };
    const elso::Config config{1.0, 100.0};
    const auto result = elso::optimize(supplies, demands, config);
    require(result.allocations.size() == 1, "one inventory unit should create one allocation");
    require(result.allocations.front().demand_id == "D-HIGH",
            "the higher-priority demand should receive scarce inventory");
    require(result.total_unmet == 1, "one demand unit should remain unmet");
    require(result.total_delivered == 1, "one demand unit should be delivered");
}

void test_nearest_destination_is_preferred_at_equal_priority() {
    const std::vector<elso::Supply> supplies{{"S1", "Depot", "food", 1, 0.0, 0.0}};
    const std::vector<elso::Demand> demands{
        {"D-FAR", "Far site", "food", 1, 3, 1.0, 0.0},
        {"D-NEAR", "Nearby site", "food", 1, 3, 0.1, 0.0}
    };
    const auto result = elso::optimize(supplies, demands, elso::Config{1.0, 1000.0});
    require(result.allocations.size() == 1, "one inventory unit should create one allocation");
    require(result.allocations.front().demand_id == "D-NEAR",
            "the nearest equal-priority demand should receive scarce inventory");
    require(result.total_unmet == 1, "the other demand should be reported as unmet");
    require(result.allocations.front().distance_km > 10.0 &&
            result.allocations.front().distance_km < 12.0,
            "the selected shipment distance should be calculated");
}

void test_global_assignment_can_beat_local_nearest_choice() {
    const std::vector<elso::Supply> supplies{
        {"S1", "West Depot", "medicine", 1, 0.0, 0.0},
        {"S2", "East Depot", "medicine", 1, 10.0, 0.0}
    };
    const std::vector<elso::Demand> demands{
        {"D1", "Central Clinic", "medicine", 1, 3, 1.0, 0.0},
        {"D2", "Western Clinic", "medicine", 1, 3, -10.0, 0.0}
    };
    const auto result = elso::optimize(supplies, demands, elso::Config{1.0, 100000.0});
    require(result.allocations.size() == 2, "both demand points should be served");
    bool west_to_west = false;
    bool east_to_central = false;
    for (const auto& allocation : result.allocations) {
        west_to_west = west_to_west ||
            (allocation.supply_id == "S1" && allocation.demand_id == "D2");
        east_to_central = east_to_central ||
            (allocation.supply_id == "S2" && allocation.demand_id == "D1");
    }
    require(west_to_west && east_to_central,
            "global min-cost flow should account for the combined assignment cost");
}

void test_duplicate_identifiers_are_rejected() {
    const std::vector<elso::Supply> supplies{
        {"S1", "Depot A", "food", 1, 0.0, 0.0},
        {"S1", "Depot B", "food", 1, 0.0, 0.0}
    };
    const std::vector<elso::Demand> demands{{"D1", "Site", "food", 1, 3, 0.0, 0.0}};
    bool rejected = false;
    try {
        (void)elso::optimize(supplies, demands);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "duplicate supply identifiers should be rejected");
}

void test_item_matching_is_case_insensitive_and_shortage_is_explicit() {
    const std::vector<elso::Supply> supplies{{"S1", "Depot", "Water", 2, 0.0, 0.0}};
    const std::vector<elso::Demand> demands{
        {"D1", "Site A", "water", 3, 4, 0.0, 0.0},
        {"D2", "Site B", "medicine", 2, 5, 0.0, 0.0}
    };
    const auto result = elso::optimize(supplies, demands, elso::Config{1.0, 100.0});
    require(result.total_requested == 5, "requested quantity total should be correct");
    require(result.total_available == 2, "available quantity total should be correct");
    require(result.total_delivered == 2, "only compatible stock should be delivered");
    require(result.total_unmet == 3, "unavailable products should be counted as unmet");
    require(result.fulfillment[0].delivered == 2 && result.fulfillment[0].unmet == 1,
            "case-insensitive matching should permit water allocation");
    require(result.fulfillment[1].unmet == 2,
            "a product with no matching inventory should remain unmet");
}

void test_empty_inventory_is_valid_and_all_demand_is_reported_unmet() {
    const std::vector<elso::Supply> supplies;
    const std::vector<elso::Demand> demands{{"D1", "Shelter", "food", 7, 2, 0.0, 0.0}};
    const auto result = elso::optimize(supplies, demands);
    require(result.allocations.empty(), "empty inventory must not generate allocations");
    require(result.total_unmet == 7, "all demand should be recorded as unmet");
}

void test_csv_quotes_and_output_files() {
    const auto directory = temporary_directory();
    std::filesystem::create_directories(directory);
    try {
        const auto supplies_path = directory / "supplies.csv";
        const auto demands_path = directory / "demands.csv";
        {
            std::ofstream file(supplies_path);
            file << "supply_id,location,item,quantity,latitude,longitude\n"
                 << "S1,\"North, Central Depot\",water,3,28.6,77.2\n";
        }
        {
            std::ofstream file(demands_path);
            file << "demand_id,location,item,quantity,priority,latitude,longitude\n"
                 << "D1,\"Shelter \"\"A\"\"\",water,2,5,28.6,77.2\n";
        }
        const auto supplies = elso::load_supplies(supplies_path);
        const auto demands = elso::load_demands(demands_path);
        require(supplies.size() == 1 && supplies[0].location == "North, Central Depot",
                "quoted CSV field with a comma should parse");
        require(demands.size() == 1 && demands[0].location == "Shelter \"A\"",
                "escaped quotes in CSV fields should parse");
        const auto result = elso::optimize(supplies, demands);
        const auto output = directory / "results";
        elso::write_result(result, elso::Config{}, output);
        require(std::filesystem::exists(output / "allocations.csv"), "allocations.csv should be written");
        require(std::filesystem::exists(output / "demand_fulfillment.csv"),
                "demand_fulfillment.csv should be written");
        require(std::filesystem::exists(output / "summary.json"), "summary.json should be written");
    } catch (...) {
        std::filesystem::remove_all(directory);
        throw;
    }
    std::filesystem::remove_all(directory);
}

void test_invalid_coordinates_are_rejected() {
    const std::vector<elso::Supply> supplies{{"S1", "Depot", "food", 1, 95.0, 0.0}};
    const std::vector<elso::Demand> demands{{"D1", "Site", "food", 1, 3, 0.0, 0.0}};
    bool rejected = false;
    try {
        (void)elso::optimize(supplies, demands);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "latitude outside the geographic range should be rejected");
}

void test_invalid_configuration_is_rejected() {
    const std::vector<elso::Supply> supplies{{"S1", "Depot", "food", 1, 0.0, 0.0}};
    const std::vector<elso::Demand> demands{{"D1", "Site", "food", 1, 3, 0.0, 0.0}};
    bool rejected = false;
    try {
        (void)elso::optimize(supplies, demands, elso::Config{-1.0, 100.0});
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    require(rejected, "negative transport cost should be rejected");
}

}  // namespace

int main() {
    try {
        test_haversine_distance();
        test_high_priority_demand_is_preferred();
        test_nearest_destination_is_preferred_at_equal_priority();
        test_global_assignment_can_beat_local_nearest_choice();
        test_duplicate_identifiers_are_rejected();
        test_item_matching_is_case_insensitive_and_shortage_is_explicit();
        test_empty_inventory_is_valid_and_all_demand_is_reported_unmet();
        test_csv_quotes_and_output_files();
        test_invalid_coordinates_are_rejected();
        test_invalid_configuration_is_rejected();
        std::cout << "All ELSO engine tests passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Test failure: " << error.what() << '\n';
        return 1;
    }
}
