"""Validate the machine-readable report emitted by a CLI integration test."""

import json
import sys
from decimal import Decimal, InvalidOperation
from pathlib import Path


def load_summary(summary_path: Path) -> dict:
    """Load JSON decimal numbers without converting them through binary floats."""
    with summary_path.open("r", encoding="utf-8") as handle:
        return json.load(handle, parse_float=Decimal)


def _decimal_value(value, label: str) -> Decimal:
    try:
        parsed = Decimal(str(value))
    except (InvalidOperation, TypeError, ValueError) as error:
        raise SystemExit(f"{label} must be a valid decimal number") from error
    if not parsed.is_finite():
        raise SystemExit(f"{label} must be finite")
    return parsed


def validate_summary(summary: dict) -> None:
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

    fulfillment_rate = _decimal_value(
        summary["fulfillment_rate_percent"], "fulfillment_rate_percent"
    )
    if not Decimal("0") <= fulfillment_rate <= Decimal("100"):
        raise SystemExit("fulfillment rate must be between zero and one hundred")
    if summary["currency"] != "INR":
        raise SystemExit("summary currency must be INR")

    transport = _decimal_value(summary["transport_cost"], "transport_cost")
    shortage = _decimal_value(summary["shortage_penalty_cost"], "shortage_penalty_cost")
    total = _decimal_value(summary["total_cost"], "total_cost")
    if transport < 0 or shortage < 0 or total < 0:
        raise SystemExit("summary costs cannot be negative")
    if transport + shortage != total:
        raise SystemExit("transport and shortage costs must reconcile to total cost")

    expected_status = "fully_fulfilled" if summary["total_unmet"] == 0 else "partially_fulfilled"
    if summary["status"] != expected_status:
        raise SystemExit("summary status does not match the unmet quantity")


def main() -> int:
    if len(sys.argv) != 2:
        raise SystemExit("usage: check_summary.py SUMMARY.json")
    summary = load_summary(Path(sys.argv[1]))
    validate_summary(summary)
    print("Summary JSON is valid and its quantities and costs reconcile.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
