"""Validate the machine-readable report emitted by a CLI integration test."""

import json
import sys
from decimal import Decimal, InvalidOperation
from pathlib import Path


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: check_summary.py SUMMARY.json")
    summary_path = Path(sys.argv[1])
    with summary_path.open("r", encoding="utf-8") as handle:
        summary = json.load(handle)

    required = {
        "status", "currency", "total_requested", "total_delivered", "total_unmet",
        "fulfillment_rate_percent", "transport_cost", "shortage_penalty_cost",
        "total_cost", "allocation_count",
    }
    missing = required - set(summary)
    if missing:
        raise SystemExit(f"summary is missing fields: {', '.join(sorted(missing))}")
    if summary["total_requested"] <= 0:
        raise SystemExit("summary must contain positive requested quantity")
    if summary["total_delivered"] + summary["total_unmet"] != summary["total_requested"]:
        raise SystemExit("delivered plus unmet quantities must equal requested quantity")
    if not 0.0 <= summary["fulfillment_rate_percent"] <= 100.0:
        raise SystemExit("fulfillment rate must be between zero and one hundred")
    if summary["currency"] != "INR":
        raise SystemExit("summary currency must be INR")
    try:
        transport = Decimal(summary["transport_cost"])
        shortage = Decimal(summary["shortage_penalty_cost"])
        total = Decimal(summary["total_cost"])
    except (InvalidOperation, TypeError) as error:
        raise SystemExit("summary costs must be decimal strings") from error
    if transport < 0 or shortage < 0 or total < 0:
        raise SystemExit("summary costs cannot be negative")
    if transport + shortage != total:
        raise SystemExit("transport and shortage costs must reconcile to total cost")
    expected_status = "fully_fulfilled" if summary["total_unmet"] == 0 else "partially_fulfilled"
    if summary["status"] != expected_status:
        raise SystemExit("summary status does not match the unmet quantity")
    print("Summary JSON is valid and its quantities and costs reconcile.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
