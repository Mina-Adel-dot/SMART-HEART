import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
SCHEMA_DIR = ROOT / "protocol" / "schemas"

def main() -> int:
    schema_files = sorted(SCHEMA_DIR.glob("*.schema.json"))
    if not schema_files:
        print("ERROR: no protocol schemas found")
        return 1

    errors = []
    for path in schema_files:
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
            if not isinstance(data, dict):
                raise ValueError("schema root must be a JSON object")
            if data.get("$schema") != "https://json-schema.org/draft/2020-12/schema":
                raise ValueError("unexpected or missing JSON Schema draft")
            if not isinstance(data.get("properties"), dict):
                raise ValueError("schema must define a properties object")
            print(f"OK: {path.relative_to(ROOT)}")
        except (json.JSONDecodeError, OSError, ValueError) as exc:
            errors.append(f"{path}: {exc}")

    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1

    print(f"Validated {len(schema_files)} JSON schema files (syntax and baseline structure).")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
