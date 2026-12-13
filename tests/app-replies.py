"""Make deterministic Responses tool calls for an isolated ARM integration run."""
import json
from pathlib import Path

week = Path("sdk/touch/week.lua").read_text()
for n, (name, args) in enumerate([
    ("vela_app", {"action": "create", "id": "week", "value": week}),
    ("vela_app", {"action": "list", "id": "", "value": ""}),
    ("vela_device", {"action": "open", "value": "calculator"}),
    ("vela_app", {"action": "read", "id": "week", "value": ""}),
    ("vela_app", {"action": "update", "id": "week", "value": week.replace("My week", "This week")}),
    ("vela_device", {"action": "open", "value": "my/week"}),
]):
    print(json.dumps({"type": "response.output_item.done", "item": {
        "type": "function_call", "call_id": f"demo{n}", "name": name,
        "arguments": json.dumps(args)}}))
