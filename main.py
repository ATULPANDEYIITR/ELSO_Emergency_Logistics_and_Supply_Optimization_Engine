"""Preflight validator for ELSO supply and demand CSV files.

The optimization engine is implemented in C++17. This dependency-free Python
utility checks input files before a planning run and reports actionable errors.
"""

from __future__ import annotations

import argparse
import csv
import math
import sys
from pathlib import Path
from typing import Iterable, Optional

SUPPLY_COLUMNS = {
    "supply_id", "location", "item", "quantity", "latitude", "longitude"
}
DEMAND_COLUMNS = {
    "demand_id", "location", "item", "quantity", "priority", "latitude", "longitude"
}
MAX_QUANTITY = 1_000_000_000
MAX_FILE_BYTES = 64 * 1024 * 1024


def _validate_rows(path: Path, kind: str) -> tuple[list[str], int]:
    required = SUPPLY_COLUMNS if kind == "supplies" else DEMAND_COLUMNS
    identifier_column = "supply_id" if kind == "supplies" else "demand_id"
    errors: list[str] = []
    identifiers: set[str] = set()
    count = 0
    quantity_total = 0
    quantity_limit_reported = False

    try:
        if path.stat().st_size > MAX_FILE_BYTES:
            return [f"{path}: exceeds the maximum CSV file size of 64 MiB"], 0
        with path.open("r", encoding="utf-8-sig", newline="") as handle:
            reader = csv.DictReader(handle, strict=True)
            headers = reader.fieldnames or []
            if any(not header for header in headers):
                return [f"{path}: header names cannot be empty"], 0
            if len(headers) != len(set(headers)):
                return [f"{path}: duplicate column names"], 0
            missing = sorted(required - set(headers))
            if missing:
                return [f"{path}: missing required columns: {', '.join(missing)}"], 0

            for row_number, row in enumerate(reader, start=2):
                count += 1
                if count > 10_000:
                    errors.append(f"{path}: exceeds the maximum of 10000 data rows")
                    break
                if None in row:
                    errors.append(f"{path}: row {row_number}: too many CSV fields")
                    continue
                if any(value is None for value in row.values()):
                    errors.append(f"{path}: row {row_number}: too few CSV fields")
                    continue

                for column in (identifier_column, "location", "item"):
                    if not row[column].strip():
                        errors.append(f"{path}: row {row_number}: {column} cannot be empty")

                identifier = row[identifier_column].strip()
                if identifier:
                    if identifier in identifiers:
                        errors.append(
                            f"{path}: row {row_number}: duplicate {identifier_column}: {identifier}"
                        )
                    identifiers.add(identifier)

                try:
                    quantity = int(row["quantity"].strip())
                    if quantity < 1 or quantity > MAX_QUANTITY:
                        raise ValueError
                    quantity_total += quantity
                    if quantity_total > MAX_QUANTITY and not quantity_limit_reported:
                        errors.append(
                            f"{path}: total quantity exceeds {MAX_QUANTITY} units"
                        )
                        quantity_limit_reported = True
                except ValueError:
                    errors.append(
                        f"{path}: row {row_number}: quantity must be an integer from 1 to {MAX_QUANTITY}"
                    )

                for column, minimum, maximum in (
                    ("latitude", -90.0, 90.0),
                    ("longitude", -180.0, 180.0),
                ):
                    try:
                        coordinate = float(row[column].strip())
                        if not math.isfinite(coordinate) or not minimum <= coordinate <= maximum:
                            raise ValueError
                    except ValueError:
                        errors.append(
                            f"{path}: row {row_number}: {column} must be between {minimum} and {maximum}"
                        )

                if kind == "demands":
                    try:
                        priority = int(row["priority"].strip())
                        if not 1 <= priority <= 5:
                            raise ValueError
                    except ValueError:
                        errors.append(f"{path}: row {row_number}: priority must be an integer from 1 to 5")

    except (OSError, UnicodeError, csv.Error) as error:
        errors.append(f"{path}: {error}")
    return errors, count


def validate_inputs(supplies_path: Path, demands_path: Path) -> tuple[list[str], dict[str, int]]:
    supply_errors, supply_count = _validate_rows(supplies_path, "supplies")
    demand_errors, demand_count = _validate_rows(demands_path, "demands")
    errors = supply_errors + demand_errors
    if demand_count == 0 and not demand_errors:
        errors.append(f"{demands_path}: at least one demand row is required")
    return errors, {"supplies": supply_count, "demands": demand_count}


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Validate ELSO supply and demand CSV files before optimization."
    )
    parser.add_argument("--supplies", type=Path, default=Path("examples/supplies.csv"))
    parser.add_argument("--demands", type=Path, default=Path("examples/demands.csv"))
    return parser


def main(argv: Optional[Iterable[str]] = None) -> int:
    args = build_parser().parse_args(argv)
    errors, counts = validate_inputs(args.supplies, args.demands)
    if errors:
        for error in errors:
            print(f"ERROR: {error}", file=sys.stderr)
        print(f"Validation failed with {len(errors)} error(s).", file=sys.stderr)
        return 1
    print(
        "Input validation passed: "
        f"{counts['supplies']} supply row(s), {counts['demands']} demand row(s)."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
