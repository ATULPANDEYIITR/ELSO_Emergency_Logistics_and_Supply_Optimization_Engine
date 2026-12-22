import json
import tempfile
import unittest
from decimal import Decimal
from pathlib import Path

from check_summary import load_summary, validate_summary


class SummaryValidationTests(unittest.TestCase):
    def test_fractional_currency_costs_reconcile_exactly(self):
        summary_data = {
            "status": "partially_fulfilled",
            "currency": "INR",
            "total_requested": 10,
            "total_delivered": 5,
            "total_unmet": 5,
            "fulfillment_rate_percent": 50.0,
            "transport_cost": 0.10,
            "shortage_penalty_cost": 0.20,
            "total_cost": 0.30,
            "allocation_count": 1,
        }
        with tempfile.TemporaryDirectory() as temporary_directory:
            path = Path(temporary_directory) / "summary.json"
            path.write_text(json.dumps(summary_data), encoding="utf-8")
            summary = load_summary(path)

        self.assertIsInstance(summary["transport_cost"], Decimal)
        self.assertEqual(summary["transport_cost"], Decimal("0.1"))
        validate_summary(summary)

    def test_inconsistent_fractional_costs_are_rejected(self):
        summary = {
            "status": "partially_fulfilled",
            "currency": "INR",
            "total_requested": 10,
            "total_delivered": 5,
            "total_unmet": 5,
            "fulfillment_rate_percent": Decimal("50.0"),
            "transport_cost": Decimal("0.10"),
            "shortage_penalty_cost": Decimal("0.20"),
            "total_cost": Decimal("0.29"),
            "allocation_count": 1,
        }
        with self.assertRaises(SystemExit):
            validate_summary(summary)


if __name__ == "__main__":
    unittest.main()
