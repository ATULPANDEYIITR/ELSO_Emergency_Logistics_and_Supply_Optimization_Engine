import tempfile
import unittest
from pathlib import Path

from main import validate_inputs


class InputValidationTests(unittest.TestCase):
    def setUp(self):
        self.temporary_directory = tempfile.TemporaryDirectory()
        self.directory = Path(self.temporary_directory.name)
        self.supplies = self.directory / "supplies.csv"
        self.demands = self.directory / "demands.csv"
        self.supplies.write_text(
            "supply_id,location,item,quantity,latitude,longitude\n"
            "S1,\"Central, Depot\",water,25,28.6,77.2\n",
            encoding="utf-8",
        )
        self.demands.write_text(
            "demand_id,location,item,quantity,priority,latitude,longitude\n"
            "D1,Shelter,water,20,5,28.7,77.3\n",
            encoding="utf-8",
        )

    def tearDown(self):
        self.temporary_directory.cleanup()

    def test_valid_files(self):
        errors, counts = validate_inputs(self.supplies, self.demands)
        self.assertEqual(errors, [])
        self.assertEqual(counts, {"supplies": 1, "demands": 1})

    def test_invalid_quantity_and_priority_are_reported(self):
        self.supplies.write_text(
            "supply_id,location,item,quantity,latitude,longitude\n"
            "S1,Depot,water,0,28.6,77.2\n",
            encoding="utf-8",
        )
        self.demands.write_text(
            "demand_id,location,item,quantity,priority,latitude,longitude\n"
            "D1,Shelter,water,20,8,28.7,77.3\n",
            encoding="utf-8",
        )
        errors, _ = validate_inputs(self.supplies, self.demands)
        self.assertTrue(any("quantity must be an integer" in error for error in errors))
        self.assertTrue(any("priority must be an integer" in error for error in errors))

    def test_aggregate_quantity_limit_is_enforced(self):
        self.supplies.write_text(
            "supply_id,location,item,quantity,latitude,longitude\n"
            "S1,Depot,water,600000000,28.6,77.2\n"
            "S2,Depot,food,500000000,28.6,77.2\n",
            encoding="utf-8",
        )
        errors, _ = validate_inputs(self.supplies, self.demands)
        self.assertTrue(any("total quantity exceeds" in error for error in errors))

    def test_missing_required_column_is_reported(self):
        self.demands.write_text(
            "demand_id,location,item,quantity,latitude,longitude\n"
            "D1,Shelter,water,20,28.7,77.3\n",
            encoding="utf-8",
        )
        errors, _ = validate_inputs(self.supplies, self.demands)
        self.assertTrue(any("missing required columns: priority" in error for error in errors))

    def test_empty_header_name_is_rejected(self):
        self.supplies.write_text(
            "supply_id,location,item,quantity,latitude,longitude,\n"
            "S1,Depot,water,25,28.6,77.2,\n",
            encoding="utf-8",
        )
        errors, counts = validate_inputs(self.supplies, self.demands)
        self.assertTrue(any("header names cannot be empty" in error for error in errors))
        self.assertEqual(counts["supplies"], 0)

    def test_quoted_numeric_fields_allow_surrounding_whitespace(self):
        self.supplies.write_text(
            "supply_id,location,item,quantity,latitude,longitude\\n"
            "S1,Depot,water,\\" 25 \\",\\" 28.6 \\",\\" 77.2 \\"\\n",
            encoding="utf-8",
        )
        self.demands.write_text(
            "demand_id,location,item,quantity,priority,latitude,longitude\\n"
            "D1,Shelter,water,\\" 20 \\",\\" 5 \\",\\" 28.7 \\",\\" 77.3 \\"\\n",
            encoding="utf-8",
        )
        errors, counts = validate_inputs(self.supplies, self.demands)
        self.assertEqual(errors, [])
        self.assertEqual(counts, {"supplies": 1, "demands": 1})

    def test_oversized_csv_is_rejected_before_reading(self):
        with self.supplies.open("wb") as handle:
            handle.truncate(64 * 1024 * 1024 + 1)
        errors, _ = validate_inputs(self.supplies, self.demands)
        self.assertTrue(any("maximum CSV file size of 64 MiB" in error for error in errors))

    def test_empty_demands_are_rejected(self):
        self.demands.write_text(
            "demand_id,location,item,quantity,priority,latitude,longitude\n",
            encoding="utf-8",
        )
        errors, counts = validate_inputs(self.supplies, self.demands)
        self.assertTrue(any("at least one demand row is required" in error for error in errors))
        self.assertEqual(counts["demands"], 0)


if __name__ == "__main__":
    unittest.main()
