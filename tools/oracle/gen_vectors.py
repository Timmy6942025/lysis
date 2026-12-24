#!/usr/bin/env python3
"""Convert the W0-4 ISA-matrix decoder vectors JSON into the TSV fixture used by
tests/differential/vector_tests.blood. Re-run after updating tests/differential/vectors/."""
import json, os

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "tests", "differential", "vectors", "test-vectors.json")
DST = os.path.join(ROOT, "tests", "differential", "fixtures", "vectors.tsv")

cs = json.load(open(SRC))
with open(DST, "w") as f:
    f.write("# id\tcategory\ttier\thex\tlength\tintel\n")
    for c in cs:
        f.write("\t".join([c["id"], c["category"], str(c["tier"]), c["bytes_hex"],
                           str(c["length"]), c["expected_decode_intel"].replace("\t", " ").replace("\n", " ").replace("\r", " ")]) + "\n")
print(f"vectors: {len(cs)} -> {os.path.relpath(DST, ROOT)}")
