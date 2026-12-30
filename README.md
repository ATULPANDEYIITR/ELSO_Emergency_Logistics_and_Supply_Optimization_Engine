# ELSO: Emergency Logistics and Supply Optimization Engine

ELSO is a dependency-free C++17 command-line decision-support tool for allocating emergency inventory to multiple relief locations. It matches available supplies to item-specific demand, uses geographic distance to estimate transport cost, prioritizes critical demand, and makes any unmet quantity explicit.

The optimizer is intended for planning studies and demonstrations. It is not a certified dispatch, routing, or life-safety system. Validate input data and have qualified logistics personnel review every plan before operational use.

## Features

- Global min-cost flow optimization across compatible supply depots and demand locations.
- Haversine distance calculation from latitude/longitude coordinates.
- Priority-weighted shortage penalties, so scarce stock is preferentially allocated to higher-priority requests when the modeled cost supports that decision.
- Explicit accounting for delivered units, unmet demand, shipment costs, and shortage penalties.
- Strict CSV input validation, including quoted fields, duplicate identifiers, numeric ranges, and required columns.
- Machine-readable JSON summary and CSV allocation/fulfillment reports.
- Python preflight validator, C++ unit tests, CTest integration, and GitHub Actions CI.
- No third-party runtime libraries or paid services.

## Requirements

- CMake 3.20 or newer.
- A C++17 compiler: GCC 10+, Clang 12+, or a current MSVC toolchain.
- Python 3.9+ for the optional preflight validator and Python tests.

The C++ optimizer itself has no third-party dependencies.

## Build

From the repository root:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
    cmake --build build --config Release --parallel
    ctest --test-dir build --build-config Release --output-on-failure

The executable is build/elso on Linux/macOS and build/Release/elso.exe with the Visual Studio generator on Windows.

## Input files

The engine accepts two UTF-8 CSV files. Each file is limited to 64 MiB and 10,000 data rows. Header names are case-sensitive; extra columns are allowed, but every row must have the same number of fields as the header. Values may be quoted using standard CSV double-quote escaping. Unquoted field padding is trimmed; whitespace inside quoted text fields is preserved. For numeric fields (`quantity`, `priority`, `latitude`, and `longitude`), surrounding whitespace is ignored whether or not the value is quoted.

### Supplies

Required columns:

| Column | Meaning | Validation |
|---|---|---|
| supply_id | Unique inventory record identifier | Non-empty; unique within the supply file |
| location | Depot or warehouse name | Non-empty |
| item | Supply item or commodity | Non-empty; matched case-insensitively |
| quantity | Available units | Integer from 1 to 1,000,000,000 |
| latitude | Depot latitude | Decimal degrees, -90 to 90 |
| longitude | Depot longitude | Decimal degrees, -180 to 180 |

### Demands

Required columns:

| Column | Meaning | Validation |
|---|---|---|
| demand_id | Unique request identifier | Non-empty; unique within the demand file |
| location | Relief site, shelter, or facility | Non-empty |
| item | Requested supply item | Non-empty; matched case-insensitively |
| quantity | Requested units | Integer from 1 to 1,000,000,000 |
| priority | Relative urgency | Integer from 1 (lowest) to 5 (highest) |
| latitude | Demand latitude | Decimal degrees, -90 to 90 |
| longitude | Demand longitude | Decimal degrees, -180 to 180 |

Coordinates must use the same geographic datum (normally WGS84). The engine does not geocode place names. A demand with no compatible stock is still represented in the fulfillment report as unmet.

Sample files are in examples/.

## Run

Build first, then run the sample scenario from the repository root.

    # Optional preflight check
    python main.py --supplies examples/supplies.csv --demands examples/demands.csv

    # Optimize the sample scenario
    ./build/elso \
      --supplies examples/supplies.csv \
      --demands examples/demands.csv \
      --output output \
      --cost-per-km 1.00 \
      --shortage-penalty 1000.00

On Windows, replace ./build/elso with build/Release/elso.exe. The optimizer reports requested, delivered, and unmet units, the fulfillment rate, transport cost, shortage penalty, and the output directory. Running the command again replaces the three generated report files in the selected output directory.

### Configuration

Command-line options override environment defaults.

| Option | Environment variable | Default | Meaning |
|---|---|---:|---|
| --cost-per-km | ELSO_COST_PER_KM | 1.00 | INR per shipped unit per kilometre |
| --shortage-penalty | ELSO_SHORTAGE_PENALTY | 1000.00 | Base INR-equivalent objective penalty per unmet unit, multiplied by demand priority |
| --output | ELSO_OUTPUT_DIR | output | Directory for generated reports |

The repository includes .env.example as a reference for these variables. ELSO does not automatically load a .env file; export the variables in the shell or configure them in the process environment. No credentials or secrets are required.

## Optimization model

The engine creates a capacitated network with supply nodes, demand nodes, and an explicit shortage option for each demand. Compatible supply-to-demand edges are priced using great-circle distance multiplied by cost_per_km. An unmet-demand edge is priced at shortage_penalty × priority. A successive-shortest-path min-cost flow solver chooses a globally cost-minimizing allocation while accounting for every requested unit.

This model treats each item as interchangeable within its item name and quantity unit. It does not model vehicle capacities, road-network travel times, multiple transport legs, delivery windows, shelf life, handling constraints, stock reservations, or real-time disruptions. Its geographic distance is straight-line distance, not a road route. Penalty cost is an optimization weight, not a measured financial loss.

The planner accepts up to 10,000 rows per input file and rejects planning matrices exceeding 1,000,000 compatible supply-demand pairs. Total inventory and demand quantities are each limited to 1,000,000,000 units to bound calculations.

## Output files

The selected output directory contains:

- allocations.csv: non-zero shipments, source and destination IDs, item, quantity, distance, and modeled transport cost.
- demand_fulfillment.csv: requested, delivered, and unmet quantities by demand ID, including priority and shortage penalty.
- summary.json: run status, configuration, totals, fulfillment percentage, objective costs, and number of non-zero allocations.

All monetary values in reports are expressed in INR. ELSO refuses to write a report over either input CSV, even when an input uses one of the report filenames. Reports are written only after the optimization succeeds.

## Python preflight validator

The Python helper checks CSV structure, required columns, identifiers, quantities, coordinates, and priorities. It does not run the optimizer.

    python main.py --supplies examples/supplies.csv --demands examples/demands.csv
    python -m unittest discover -s tests -p 'test_validate_data.py' -v
    python tests/check_summary.py output/summary.json

## Tests and CI

The C++ unit suite covers geographic distance, priority-aware allocation, globally optimal assignment, nearest-location allocation, item matching, unmet demand, CSV quoting, report generation, duplicate IDs, invalid configuration, input limits, and protection against overwriting input files. CTest also checks CLI help/version and missing-argument handling, executes the sample scenario, validates its JSON summary and exact decimal cost reconciliation, and runs Python validator tests when Python is available.

GitHub Actions builds and tests on Ubuntu and Windows for pushes and pull requests to main.

## Architecture

    main.cpp                      CLI, options, environment defaults
    include/elso/engine.hpp       Public data model and engine API
    src/csv.cpp                   CSV parsing and schema/data validation
    src/engine.cpp                Distance model, min-cost flow, report writer
    tests/test_engine.cpp         C++ engine tests
    tests/test_validate_data.py   Python preflight tests
    main.py                       Python CSV preflight validator
    examples/                     Example supply and demand datasets
    .github/workflows/ci.yml      Build and test automation

## Troubleshooting

- CMake cannot find a compiler: install a C++17 toolchain and rerun the configure command.
- A CSV column is missing: check the exact required header names in the tables above.
- A numeric field is rejected: remove separators and units; use plain decimal coordinates, integer quantities, and priority values 1 through 5.
- The plan contains unmet quantities: inspect available stock for matching item names, coordinates, priorities, and the configured shortage penalty. Unmet demand is reported, not silently discarded.
- A run is rejected for size: reduce the number of compatible supply-demand pairs or divide the planning exercise into smaller, independently reviewed scenarios.
- Reports are not created: confirm the selected output directory is writable and that the process has permission to create it.

## Operational and security notes

Input CSVs are treated as untrusted data. Do not put personal, classified, or otherwise restricted data in sample runs. Keep generated reports in access-controlled storage appropriate to their contents. The tool makes no network calls and stores no credentials. Always independently verify coordinates, quantities, units, transport assumptions, and priority assignments before acting on an optimization result.
