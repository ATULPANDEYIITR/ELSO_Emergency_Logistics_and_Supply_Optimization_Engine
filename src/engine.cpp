#include "elso/engine.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <filesystem>
#include <functional>
#include <fstream>
#include <iomanip>
#include <limits>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace elso {
namespace {

constexpr double kEarthRadiusKm = 6371.0088;
constexpr std::size_t kMaximumPlanningArcs = 1'000'000;
constexpr Quantity kMaximumTotalQuantity = 1'000'000'000;
constexpr Cents kInfinity = std::numeric_limits<Cents>::max() / 4;

std::string normalize_item(const std::string& item) {
    std::string normalized;
    normalized.reserve(item.size());
    for (const unsigned char character : item) {
        normalized.push_back(static_cast<char>(std::tolower(character)));
    }
    return normalized;
}

Cents to_cents(double amount, const std::string& label) {
    if (!std::isfinite(amount) || amount < 0.0 || amount > 100'000'000'000.0) {
        throw std::invalid_argument(label + " must be finite and between 0 and 100000000000");
    }
    return static_cast<Cents>(std::llround(amount * 100.0));
}

Cents checked_cost(Cents unit_cost, Quantity quantity, const std::string& label) {
    if (unit_cost < 0 || quantity < 0 ||
        (unit_cost != 0 && quantity > std::numeric_limits<Cents>::max() / unit_cost)) {
        throw std::overflow_error(label + " exceeds the supported monetary range");
    }
    return unit_cost * quantity;
}

std::string format_cents(Cents amount) {
    std::ostringstream formatted;
    formatted << amount / 100 << '.' << std::setw(2) << std::setfill('0') << amount % 100;
    return formatted.str();
}

std::string csv_escape(const std::string& value) {
    if (value.find_first_of(",\"\r\n") == std::string::npos) {
        return value;
    }
    std::string escaped = "\"";
    for (const char character : value) {
        if (character == '"') {
            escaped += "\"\"";
        } else {
            escaped.push_back(character);
        }
    }
    escaped.push_back('"');
    return escaped;
}

class MinCostFlow {
public:
    struct Edge {
        int to{};
        int reverse_index{};
        Quantity capacity{};
        Cents cost{};
        Quantity original_capacity{};
    };

    explicit MinCostFlow(int node_count) : graph_(static_cast<std::size_t>(node_count)) {}

    std::size_t add_edge(int from, int to, Quantity capacity, Cents cost) {
        if (capacity < 0 || cost < 0) {
            throw std::invalid_argument("flow edges require nonnegative capacity and cost");
        }
        const int forward_index = static_cast<int>(graph_.at(static_cast<std::size_t>(from)).size());
        const int reverse_index = static_cast<int>(graph_.at(static_cast<std::size_t>(to)).size());
        graph_[static_cast<std::size_t>(from)].push_back(
            Edge{to, reverse_index, capacity, cost, capacity});
        graph_[static_cast<std::size_t>(to)].push_back(
            Edge{from, forward_index, 0, -cost, 0});
        return static_cast<std::size_t>(forward_index);
    }

    Quantity run(int source, int sink, Quantity requested_flow) {
        const std::size_t node_count = graph_.size();
        std::vector<Cents> potential(node_count, 0);
        std::vector<Cents> distance(node_count, kInfinity);
        std::vector<int> previous_node(node_count, -1);
        std::vector<int> previous_edge(node_count, -1);
        Quantity total_flow = 0;

        while (total_flow < requested_flow) {
            std::fill(distance.begin(), distance.end(), kInfinity);
            std::fill(previous_node.begin(), previous_node.end(), -1);
            std::fill(previous_edge.begin(), previous_edge.end(), -1);
            using QueueEntry = std::pair<Cents, int>;
            std::priority_queue<QueueEntry, std::vector<QueueEntry>, std::greater<QueueEntry>> queue;
            distance[static_cast<std::size_t>(source)] = 0;
            queue.emplace(0, source);

            while (!queue.empty()) {
                const auto [current_distance, node] = queue.top();
                queue.pop();
                if (current_distance != distance[static_cast<std::size_t>(node)]) {
                    continue;
                }
                const auto& edges = graph_[static_cast<std::size_t>(node)];
                for (std::size_t edge_index = 0; edge_index < edges.size(); ++edge_index) {
                    const Edge& edge = edges[edge_index];
                    if (edge.capacity <= 0) {
                        continue;
                    }
                    const Cents reduced_cost = edge.cost +
                        potential[static_cast<std::size_t>(node)] -
                        potential[static_cast<std::size_t>(edge.to)];
                    if (reduced_cost < 0) {
                        throw std::logic_error("negative reduced cost encountered in optimizer");
                    }
                    if (current_distance > kInfinity - reduced_cost) {
                        continue;
                    }
                    const Cents candidate = current_distance + reduced_cost;
                    if (candidate < distance[static_cast<std::size_t>(edge.to)]) {
                        distance[static_cast<std::size_t>(edge.to)] = candidate;
                        previous_node[static_cast<std::size_t>(edge.to)] = node;
                        previous_edge[static_cast<std::size_t>(edge.to)] =
                            static_cast<int>(edge_index);
                        queue.emplace(candidate, edge.to);
                    }
                }
            }

            if (distance[static_cast<std::size_t>(sink)] == kInfinity) {
                break;
            }
            for (std::size_t node = 0; node < node_count; ++node) {
                if (distance[node] < kInfinity) {
                    potential[node] += distance[node];
                }
            }

            Quantity increment = requested_flow - total_flow;
            for (int node = sink; node != source;
                 node = previous_node[static_cast<std::size_t>(node)]) {
                const int parent = previous_node[static_cast<std::size_t>(node)];
                if (parent < 0) {
                    throw std::logic_error("optimizer could not reconstruct an augmenting path");
                }
                const Edge& edge = graph_[static_cast<std::size_t>(parent)]
                                        [static_cast<std::size_t>(previous_edge[static_cast<std::size_t>(node)])];
                increment = std::min(increment, edge.capacity);
            }

            for (int node = sink; node != source;
                 node = previous_node[static_cast<std::size_t>(node)]) {
                const int parent = previous_node[static_cast<std::size_t>(node)];
                const int edge_index = previous_edge[static_cast<std::size_t>(node)];
                Edge& edge = graph_[static_cast<std::size_t>(parent)]
                                  [static_cast<std::size_t>(edge_index)];
                Edge& reverse = graph_[static_cast<std::size_t>(node)]
                                     [static_cast<std::size_t>(edge.reverse_index)];
                edge.capacity -= increment;
                reverse.capacity += increment;
            }
            total_flow += increment;
        }
        return total_flow;
    }

    const Edge& edge(int node, std::size_t edge_index) const {
        return graph_.at(static_cast<std::size_t>(node)).at(edge_index);
    }

private:
    std::vector<std::vector<Edge>> graph_;
};

}  // namespace

double haversine_km(double latitude_a, double longitude_a,
                    double latitude_b, double longitude_b) {
    constexpr double pi = 3.14159265358979323846;
    const auto radians = [pi](double degrees) { return degrees * pi / 180.0; };
    const double lat_a = radians(latitude_a);
    const double lat_b = radians(latitude_b);
    const double delta_latitude = radians(latitude_b - latitude_a);
    const double delta_longitude = radians(longitude_b - longitude_a);
    const double sin_latitude = std::sin(delta_latitude / 2.0);
    const double sin_longitude = std::sin(delta_longitude / 2.0);
    const double a = sin_latitude * sin_latitude +
        std::cos(lat_a) * std::cos(lat_b) * sin_longitude * sin_longitude;
    const double bounded_a = std::clamp(a, 0.0, 1.0);
    return 2.0 * kEarthRadiusKm * std::asin(std::sqrt(bounded_a));
}

PlanningResult optimize(const std::vector<Supply>& supplies,
                        const std::vector<Demand>& demands, const Config& config) {
    if (demands.empty()) {
        throw std::invalid_argument("at least one demand row is required");
    }
    if (!std::isfinite(config.cost_per_km) || config.cost_per_km < 0.0 ||
        config.cost_per_km > 1'000'000.0) {
        throw std::invalid_argument("cost_per_km must be between 0 and 1000000");
    }
    if (!std::isfinite(config.shortage_penalty_per_priority) ||
        config.shortage_penalty_per_priority <= 0.0 ||
        config.shortage_penalty_per_priority > 1'000'000.0) {
        throw std::invalid_argument("shortage penalty must be greater than 0 and at most 1000000");
    }

    std::unordered_set<std::string> supply_ids;
    std::unordered_set<std::string> demand_ids;
    Quantity total_requested = 0;
    Quantity total_available = 0;
    for (const auto& supply : supplies) {
        if (supply.id.empty() || supply.location.empty() || supply.item.empty() ||
            supply.quantity <= 0 || supply.quantity > 1'000'000'000 ||
            !std::isfinite(supply.latitude) || supply.latitude < -90.0 || supply.latitude > 90.0 ||
            !std::isfinite(supply.longitude) || supply.longitude < -180.0 || supply.longitude > 180.0) {
            throw std::invalid_argument("supply records contain an invalid field");
        }
        if (!supply_ids.insert(supply.id).second) {
            throw std::invalid_argument("duplicate supply_id: " + supply.id);
        }
        if (total_available > kMaximumTotalQuantity - supply.quantity) {
            throw std::invalid_argument("total available quantity exceeds 1000000000 units");
        }
        total_available += supply.quantity;
    }
    for (const auto& demand : demands) {
        if (demand.id.empty() || demand.location.empty() || demand.item.empty() ||
            demand.quantity <= 0 || demand.quantity > 1'000'000'000 ||
            demand.priority < 1 || demand.priority > 5 ||
            !std::isfinite(demand.latitude) || demand.latitude < -90.0 || demand.latitude > 90.0 ||
            !std::isfinite(demand.longitude) || demand.longitude < -180.0 || demand.longitude > 180.0) {
            throw std::invalid_argument("demand records contain an invalid field");
        }
        if (!demand_ids.insert(demand.id).second) {
            throw std::invalid_argument("duplicate demand_id: " + demand.id);
        }
        if (total_requested > kMaximumTotalQuantity - demand.quantity) {
            throw std::invalid_argument("total requested quantity exceeds 1000000000 units");
        }
        total_requested += demand.quantity;
    }

    const int source = 0;
    const int first_supply = 1;
    const int first_demand = first_supply + static_cast<int>(supplies.size());
    const int sink = first_demand + static_cast<int>(demands.size());
    MinCostFlow network(sink + 1);
    struct AssignmentReference {
        std::size_t supply_index;
        std::size_t edge_index;
        double distance_km;
    };
    std::vector<std::vector<AssignmentReference>> assignment_edges(demands.size());
    std::vector<std::size_t> shortage_edges(demands.size());
    std::size_t planning_arc_count = 0;

    for (std::size_t supply_index = 0; supply_index < supplies.size(); ++supply_index) {
        const auto& supply = supplies[supply_index];
        network.add_edge(source, first_supply + static_cast<int>(supply_index), supply.quantity, 0);
    }
    for (std::size_t demand_index = 0; demand_index < demands.size(); ++demand_index) {
        const auto& demand = demands[demand_index];
        const Cents shortage_unit_cost = to_cents(
            config.shortage_penalty_per_priority * static_cast<double>(demand.priority),
            "shortage penalty");
        if (shortage_unit_cost == 0) {
            throw std::invalid_argument("shortage penalty must be at least 0.01 per priority level");
        }
        shortage_edges[demand_index] = network.add_edge(
            source, first_demand + static_cast<int>(demand_index), demand.quantity,
            shortage_unit_cost);
        network.add_edge(first_demand + static_cast<int>(demand_index), sink,
                         demand.quantity, 0);
    }

    for (std::size_t supply_index = 0; supply_index < supplies.size(); ++supply_index) {
        const auto& supply = supplies[supply_index];
        for (std::size_t demand_index = 0; demand_index < demands.size(); ++demand_index) {
            const auto& demand = demands[demand_index];
            if (normalize_item(supply.item) != normalize_item(demand.item)) {
                continue;
            }
            ++planning_arc_count;
            if (planning_arc_count > kMaximumPlanningArcs) {
                throw std::invalid_argument("planning matrix exceeds 1000000 compatible supply-demand pairs");
            }
            const double distance = haversine_km(supply.latitude, supply.longitude,
                                                 demand.latitude, demand.longitude);
            const Cents unit_cost = to_cents(distance * config.cost_per_km,
                                             "per-unit transport cost");
            const std::size_t edge_index = network.add_edge(
                first_supply + static_cast<int>(supply_index),
                first_demand + static_cast<int>(demand_index),
                std::min(supply.quantity, demand.quantity), unit_cost);
            assignment_edges[demand_index].push_back({supply_index, edge_index, distance});
        }
    }

    const Quantity flow = network.run(source, sink, total_requested);
    if (flow != total_requested) {
        throw std::runtime_error("optimizer could not account for every requested unit");
    }

    PlanningResult result;
    result.total_requested = total_requested;
    result.total_available = total_available;
    result.fulfillment.reserve(demands.size());

    for (std::size_t demand_index = 0; demand_index < demands.size(); ++demand_index) {
        const auto& demand = demands[demand_index];
        DemandFulfillment fulfillment;
        fulfillment.demand_id = demand.id;
        fulfillment.location = demand.location;
        fulfillment.item = demand.item;
        fulfillment.requested = demand.quantity;
        fulfillment.priority = demand.priority;

        const Cents shortage_unit_cost = to_cents(
            config.shortage_penalty_per_priority * static_cast<double>(demand.priority),
            "shortage penalty");
        const auto& shortage_edge = network.edge(source, shortage_edges[demand_index]);
        fulfillment.unmet = shortage_edge.original_capacity - shortage_edge.capacity;
        fulfillment.delivered = demand.quantity - fulfillment.unmet;
        fulfillment.shortage_penalty = checked_cost(shortage_unit_cost, fulfillment.unmet,
                                                     "shortage penalty");
        result.total_delivered += fulfillment.delivered;
        result.total_unmet += fulfillment.unmet;
        if (result.shortage_penalty_cost >
            std::numeric_limits<Cents>::max() - fulfillment.shortage_penalty) {
            throw std::overflow_error("total shortage penalty exceeds the supported monetary range");
        }
        result.shortage_penalty_cost += fulfillment.shortage_penalty;
        result.fulfillment.push_back(std::move(fulfillment));
    }

    // Reconstruct shipment flows from the forward edges recorded for each demand.
    for (std::size_t demand_index = 0; demand_index < demands.size(); ++demand_index) {
        const auto& demand = demands[demand_index];
        for (const auto& reference : assignment_edges[demand_index]) {
            const int supply_node = first_supply + static_cast<int>(reference.supply_index);
            const auto& edge = network.edge(supply_node, reference.edge_index);
            const Quantity quantity = edge.original_capacity - edge.capacity;
            if (quantity <= 0) {
                continue;
            }
            const Cents unit_cost = to_cents(reference.distance_km * config.cost_per_km,
                                             "per-unit transport cost");
            const Cents shipment_cost = checked_cost(unit_cost, quantity, "shipment cost");
            if (result.transport_cost > std::numeric_limits<Cents>::max() - shipment_cost) {
                throw std::overflow_error("total transport cost exceeds the supported monetary range");
            }
            result.transport_cost += shipment_cost;
            result.allocations.push_back(Allocation{
                supplies[reference.supply_index].id, demand.id, demand.item, quantity,
                reference.distance_km, shipment_cost});
        }
    }

    if (result.total_unmet > 0) {
        if (result.transport_cost > std::numeric_limits<Cents>::max() - result.shortage_penalty_cost) {
            throw std::overflow_error("total planning cost exceeds the supported monetary range");
        }
        result.total_cost = result.transport_cost + result.shortage_penalty_cost;
    } else {
        result.total_cost = result.transport_cost;
    }
    return result;
}

void write_result(const PlanningResult& result, const Config& config,
                  const std::filesystem::path& output_directory) {
    std::filesystem::create_directories(output_directory);
    const auto allocations_path = output_directory / "allocations.csv";
    const auto fulfillment_path = output_directory / "demand_fulfillment.csv";
    const auto summary_path = output_directory / "summary.json";

    std::ofstream allocations(allocations_path);
    if (!allocations) {
        throw std::runtime_error("cannot write output file: " + allocations_path.string());
    }
    allocations << "supply_id,demand_id,item,quantity,distance_km,transport_cost\n";
    allocations << std::fixed << std::setprecision(2);
    for (const auto& allocation : result.allocations) {
        allocations << csv_escape(allocation.supply_id) << ','
                    << csv_escape(allocation.demand_id) << ','
                    << csv_escape(allocation.item) << ','
                    << allocation.quantity << ',' << allocation.distance_km << ','
                    << format_cents(allocation.transport_cost) << '\n';
    }
    allocations.close();
    if (!allocations) {
        throw std::runtime_error("failed while writing output file: " + allocations_path.string());
    }

    std::ofstream fulfillment_file(fulfillment_path);
    if (!fulfillment_file) {
        throw std::runtime_error("cannot write output file: " + fulfillment_path.string());
    }
    fulfillment_file << "demand_id,location,item,requested,delivered,unmet,priority,shortage_penalty\n";
    fulfillment_file << std::fixed << std::setprecision(2);
    for (const auto& demand : result.fulfillment) {
        fulfillment_file << csv_escape(demand.demand_id) << ','
                         << csv_escape(demand.location) << ','
                         << csv_escape(demand.item) << ','
                         << demand.requested << ',' << demand.delivered << ','
                         << demand.unmet << ',' << demand.priority << ','
                         << format_cents(demand.shortage_penalty) << '\n';
    }
    fulfillment_file.close();
    if (!fulfillment_file) {
        throw std::runtime_error("failed while writing output file: " + fulfillment_path.string());
    }

    const double fulfillment_rate = result.total_requested == 0 ? 100.0 :
        100.0 * static_cast<double>(result.total_delivered) /
        static_cast<double>(result.total_requested);
    std::ofstream summary(summary_path);
    if (!summary) {
        throw std::runtime_error("cannot write output file: " + summary_path.string());
    }
    summary << std::fixed << std::setprecision(2)
            << "{\n"
            << "  \"status\": \"" << (result.total_unmet == 0 ? "fully_fulfilled" : "partially_fulfilled") << "\",\n"
            << "  \"currency\": \"INR\",\n"
            << "  \"cost_per_km\": " << config.cost_per_km << ",\n"
            << "  \"shortage_penalty_per_priority\": " << config.shortage_penalty_per_priority << ",\n"
            << "  \"total_requested\": " << result.total_requested << ",\n"
            << "  \"total_available\": " << result.total_available << ",\n"
            << "  \"total_delivered\": " << result.total_delivered << ",\n"
            << "  \"total_unmet\": " << result.total_unmet << ",\n"
            << "  \"fulfillment_rate_percent\": " << fulfillment_rate << ",\n"
            << "  \"transport_cost\": " << format_cents(result.transport_cost) << ",\n"
            << "  \"shortage_penalty_cost\": " << format_cents(result.shortage_penalty_cost) << ",\n"
            << "  \"total_cost\": " << format_cents(result.total_cost) << ",\n"
            << "  \"allocation_count\": " << result.allocations.size() << "\n"
            << "}\n";
    summary.close();
    if (!summary) {
        throw std::runtime_error("failed while writing output file: " + summary_path.string());
    }
}

void validate_output_paths(const std::vector<std::filesystem::path>& input_files,
                           const std::filesystem::path& output_directory) {
    const std::vector<std::string> report_names{
        "allocations.csv", "demand_fulfillment.csv", "summary.json"
    };

    for (const auto& input_file : input_files) {
        std::error_code input_error;
        const auto normalized_input = std::filesystem::weakly_canonical(input_file, input_error);
        if (input_error) {
            throw std::invalid_argument("cannot resolve input path: " + input_file.string());
        }

        for (const auto& report_name : report_names) {
            const auto report_path = output_directory / report_name;

            std::error_code exists_error;
            const bool report_exists = std::filesystem::exists(report_path, exists_error);
            if (!exists_error && report_exists) {
                std::error_code equivalent_error;
                if (std::filesystem::equivalent(input_file, report_path, equivalent_error) &&
                    !equivalent_error) {
                    throw std::invalid_argument(
                        "output report would overwrite an input file: " + input_file.string());
                }
            }

            std::error_code report_error;
            const auto normalized_report =
                std::filesystem::weakly_canonical(report_path, report_error);
            if (report_error) {
                throw std::invalid_argument("cannot resolve output report path: " +
                                            report_path.string());
            }
            if (normalized_input == normalized_report) {
                throw std::invalid_argument(
                    "output report would overwrite an input file: " + input_file.string());
            }
        }
    }
}

}  // namespace elso
