#include "elso/engine.hpp"

#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <stdexcept>
#include <sstream>
#include <string>

#ifndef ELSO_VERSION
#define ELSO_VERSION "dev"
#endif

namespace {

void print_usage(std::ostream& output) {
    output << "ELSO - Emergency Logistics and Supply Optimization Engine\n\n"
           << "Usage:\n"
           << "  elso --supplies FILE.csv --demands FILE.csv [options]\n\n"
           << "Required arguments:\n"
           << "  --supplies FILE          Supply inventory CSV\n"
           << "  --demands FILE           Destination demand CSV\n\n"
           << "Options:\n"
           << "  --output DIRECTORY       Output directory (default: output)\n"
           << "  --cost-per-km AMOUNT     Transport cost per unit per kilometre (default: 1.00)\n"
           << "  --shortage-penalty AMOUNT\n"
           << "                           Base unmet-demand penalty per unit; multiplied by priority 1-5\n"
           << "                           (default: 1000.00)\n"
           << "  --help                   Show this help\n"
           << "  --version                Show version\n\n"
           << "Environment defaults: ELSO_OUTPUT_DIR, ELSO_COST_PER_KM, ELSO_SHORTAGE_PENALTY.\n";
}

double parse_amount(const std::string& value, const std::string& option) {
    try {
        std::size_t consumed = 0;
        const double parsed = std::stod(value, &consumed);
        if (consumed != value.size() || !std::isfinite(parsed)) {
            throw std::invalid_argument("not a finite number");
        }
        return parsed;
    } catch (const std::exception&) {
        throw std::invalid_argument(option + " requires a valid finite number, received: " + value);
    }
}

std::string format_cents(elso::Cents amount) {
    std::ostringstream formatted;
    formatted << amount / 100 << '.' << std::setw(2) << std::setfill('0') << amount % 100;
    return formatted.str();
}

std::string environment_or(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value == nullptr ? fallback : std::string(value);
}

int run(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--help") {
        print_usage(std::cout);
        return 0;
    }
    if (argc == 2 && std::string(argv[1]) == "--version") {
        std::cout << "elso " << ELSO_VERSION << '\n';
        return 0;
    }

    std::map<std::string, std::string> options;
    for (int index = 1; index < argc; ++index) {
        const std::string option = argv[index];
        if (option == "--help" || option == "--version") {
            throw std::invalid_argument(option + " must be used on its own");
        }
        if (option.rfind("--", 0) != 0) {
            throw std::invalid_argument("unexpected argument: " + option);
        }
        if (option != "--supplies" && option != "--demands" && option != "--output" &&
            option != "--cost-per-km" && option != "--shortage-penalty") {
            throw std::invalid_argument("unknown option: " + option);
        }
        if (index + 1 >= argc) {
            throw std::invalid_argument("missing value for " + option);
        }
        if (!options.emplace(option, argv[++index]).second) {
            throw std::invalid_argument("option specified more than once: " + option);
        }
    }

    if (options.find("--supplies") == options.end() || options.find("--demands") == options.end()) {
        print_usage(std::cerr);
        throw std::invalid_argument("both --supplies and --demands are required");
    }

    elso::Config config;
    config.cost_per_km = parse_amount(
        options.count("--cost-per-km") ? options.at("--cost-per-km") :
        environment_or("ELSO_COST_PER_KM", "1.00"), "--cost-per-km");
    config.shortage_penalty_per_priority = parse_amount(
        options.count("--shortage-penalty") ? options.at("--shortage-penalty") :
        environment_or("ELSO_SHORTAGE_PENALTY", "1000.00"), "--shortage-penalty");

    const std::string output_directory = options.count("--output") ? options.at("--output") :
        environment_or("ELSO_OUTPUT_DIR", "output");
    if (output_directory.empty()) {
        throw std::invalid_argument("output directory cannot be empty");
    }

    const auto supplies_path = std::filesystem::path(options.at("--supplies"));
    const auto demands_path = std::filesystem::path(options.at("--demands"));
    const auto supplies = elso::load_supplies(supplies_path);
    const auto demands = elso::load_demands(demands_path);
    elso::validate_output_paths({supplies_path, demands_path}, output_directory);
    const auto result = elso::optimize(supplies, demands, config);
    elso::write_result(result, config, output_directory);

    const double fulfillment_rate = 100.0 * static_cast<double>(result.total_delivered) /
                                    static_cast<double>(result.total_requested);
    std::cout << std::fixed << std::setprecision(2)
              << "Planning completed.\n"
              << "Requested units: " << result.total_requested << '\n'
              << "Delivered units: " << result.total_delivered << '\n'
              << "Unmet units: " << result.total_unmet << '\n'
              << "Fulfillment: " << fulfillment_rate << "%\n"
              << "Transport cost (INR): " << format_cents(result.transport_cost) << '\n'
              << "Shortage penalty (INR): " << format_cents(result.shortage_penalty_cost) << '\n'
              << "Total objective cost (INR): " << format_cents(result.total_cost) << '\n'
              << "Results: " << output_directory << '\n';
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 2;
    }
}
