"""Optional independent Draft 2020-12 check. Run from the repository root."""
import json
from pathlib import Path
from jsonschema import Draft202012Validator
schema = json.loads(Path("docs/shoal.schema.json").read_text())
Draft202012Validator.check_schema(schema)
validator=Draft202012Validator(schema)
for path in sorted(Path("tests/fixtures").glob("*.shoal")):
    project=json.loads(path.read_text())
    validator.validate(project)
    project["fish"][0]["id"]=0
    assert not validator.is_valid(project)
    print(path.name,"passed")
