# Changelog

All notable changes to this project are documented here.

## [1.0.1] - 2026-12-22

### Improved
- Reject CSV input files larger than 64 MiB before loading them into memory.
- Preserve whitespace inside quoted CSV fields while trimming unquoted field padding.
- Expand regression coverage for BOM/CRLF files, malformed quotes, aggregate quantity limits, shortage economics, empty demand, CLI argument errors, quoted whitespace, and report-cost reconciliation.
- Add guarded post-CI tagging and GitHub release automation.

## [1.0.0] - 2026-12-22

### Added
- C++17 emergency supply allocation engine using min-cost flow.
- Haversine distance model and priority-weighted shortage penalties.
- Validated CSV inputs and CSV/JSON planning reports.
- Python preflight validator and sample datasets.
- C++ and Python automated tests with CMake/CTest, CLI sample-run integration coverage, summary JSON validation, and GitHub Actions CI.
- Setup, usage, configuration, model assumptions, architecture, deployment, and troubleshooting documentation.
