# ELSO implementation plan

## Definition of done

- [x] Preserve the starting repository state before editing.
- [x] Define the emergency logistics optimization scope from the repository name.
- [x] Implement validated supply and demand CSV ingestion.
- [x] Implement item-compatible, priority-aware allocation with explicit unmet demand.
- [x] Calculate geographic distance and modeled transport costs.
- [x] Generate allocations, fulfillment, and JSON summary reports.
- [x] Provide command-line and environment-based configuration.
- [x] Provide a Python preflight validator.
- [x] Add C++ and Python automated tests.
- [x] Add CI for supported compiler platforms.
- [x] Document setup, inputs, outputs, model limits, security, and troubleshooting.
- [x] Bound CSV file size and test malformed inputs, cost choices, and output reconciliation.
- [x] Create and verify the `backup-before-agent` tag at the original starter commit.
- [x] Create and verify the `v1.0.1` release tag at the CI-validated release commit and publish the GitHub release.
- [x] Complete the v1.0.2 post-release audit fixes, pass 8/8 CTest entries on Ubuntu and Windows, and publish the v1.0.2 GitHub release.
- [x] Fix exact decimal checking in summary JSON and prevent report files from overwriting input CSVs.
- [x] Verify a clean checkout, configure, build, and test using GitHub Actions on Ubuntu and Windows.
- [x] Confirm a hosted deployment is not applicable to this offline CLI application; no hosting service or configuration is required.

## Milestones

1. **Baseline and preservation:** read the repository, record baseline behavior, and preserve the original commit.
2. **Core engine:** implement input parsing, validation, geographic cost calculation, min-cost flow allocation, and report generation.
3. **Usability:** add CLI options, environment defaults, sample datasets, and a Python preflight check.
4. **Quality:** add unit tests, bounds checks, error handling, and cross-platform CI.
5. **Release readiness:** complete documentation, changelog, ignore rules, clean-runner checkout verification, and a tagged GitHub release.

## Design decisions

- Keep the application as an offline CLI. No web service, database, cloud account, or paid dependency is justified by the existing repository.
- Use C++17 and the standard library only for the optimization engine.
- Model each demand as deliverable either from compatible inventory or an explicit shortage option. This makes partial availability visible and allows priority to influence scarce-stock allocation.
- Use great-circle distance as a transparent fallback cost proxy. It is not a road-route estimate.
- Treat shortage penalties as optimization weights, not measured economic damages.
- Keep Python limited to data preflight validation rather than maintaining a second, divergent optimizer.
