"""Synthetic in-process pointer and key input for the owned test window (no OS cursor, no focus)."""
import math
import re

from runtime import RuntimeErrorDetail

UUID_PATTERN = r"[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}"
UUID = {"type": "string", "pattern": "^" + UUID_PATTERN + "$"}
COORDINATE = {"type": "number", "minimum": 0, "maximum": 16384}
GESTURES = ("click", "double_click", "down", "up", "move", "drag", "wheel", "key", "text")
STEP_ACTIONS = GESTURES + ("wait",)
ACTIONS = GESTURES + ("window", "sequence")
MAX_STEPS, MAX_WAIT_FRAMES, MAX_TEXT_BYTES = 200, 600, 256
GESTURE_FIELDS = {
    "x": COORDINATE, "y": COORDINATE, "x2": COORDINATE, "y2": COORDINATE,
    "button": {"type": "string", "enum": ["left", "right", "middle"]},
    "wheel": {"type": "number", "minimum": -32, "maximum": 32},
    "scancode": {"type": "integer", "minimum": 1, "maximum": 511},
    "text": {"type": "string", "minLength": 1, "maxLength": MAX_TEXT_BYTES},
}
STEP = {"type": "object", "properties": dict(GESTURE_FIELDS, action={"type": "string", "enum": list(STEP_ACTIONS)},
                                             frames={"type": "integer", "minimum": 1, "maximum": MAX_WAIT_FRAMES}),
        "required": ["action"], "additionalProperties": False}
FIELDS = dict(GESTURE_FIELDS, **{
    "token": UUID,
    "action": {"type": "string", "enum": list(ACTIONS)},
    "width": {"type": "integer", "minimum": 640, "maximum": 3840},
    "height": {"type": "integer", "minimum": 360, "maximum": 2160},
    "bordered": {"type": "boolean"},
    "steps": {"type": "array", "minItems": 1, "maxItems": MAX_STEPS, "items": STEP},
})
REQUIRED = {
    "click": {"x", "y"}, "double_click": {"x", "y"}, "down": {"x", "y"}, "up": {"x", "y"}, "move": {"x", "y"},
    "drag": {"x", "y", "x2", "y2"}, "wheel": {"x", "y", "wheel"}, "key": {"scancode"}, "text": {"text"}, "window": {"width", "height", "bordered"},
    "sequence": {"steps"}, "wait": {"frames"},
}
OPTIONAL = {"click": {"button"}, "double_click": {"button"}, "down": {"button"}, "up": {"button"}, "drag": {"button"}}
SCHEMAS = {
    "native_pointer": {"type": "object", "properties": FIELDS, "required": ["token", "action"], "additionalProperties": False},
    "read_pointer": {"type": "object", "properties": {"token": UUID}, "required": ["token"], "additionalProperties": False},
}
DESCRIPTIONS = {
    "native_pointer": "Queue one synthetic gesture (click, double_click, down, up, move, drag, wheel, key or text) in the owned "
                      "test window, a sequence of up to 200 such steps and waits (steps; a wait step holds frames 1 through 600) "
                      "under one token, or set the window size (window). Coordinates are window pixels. Events enter SDL's device "
                      "ingress on the game thread, one every two frames; the OS cursor and focus stay untouched. Preserve the token "
                      "and read its receipt.",
    "read_pointer": "Read the receipt of a queued synthetic gesture by its token: events sent, done and error.",
}


def check(where, action, args, extra):
    """Check one gesture or step: its required and allowed fields and their value ranges."""
    allowed = extra | REQUIRED[action] | OPTIONAL.get(action, set())
    if not REQUIRED[action] <= set(args) <= allowed:
        raise RuntimeErrorDetail("invalid_args", f"{where} {action} requires {sorted(REQUIRED[action])} and allows {sorted(allowed)}")
    for key in ("x", "y", "x2", "y2", "wheel"):
        if key in args and (type(args[key]) not in (int, float) or not math.isfinite(args[key])):
            raise RuntimeErrorDetail("invalid_args", f"{where} {key} requires a finite number")
    if "scancode" in args and (type(args["scancode"]) is not int or not 1 <= args["scancode"] <= 511):
        raise RuntimeErrorDetail("invalid_args", f"{where} scancode requires an SDL scancode 1 through 511")
    if "button" in args and args["button"] not in ("left", "right", "middle"):
        raise RuntimeErrorDetail("invalid_args", f"{where} button requires left, right or middle")
    for key, low, high in (("width", 640, 3840), ("height", 360, 2160), ("frames", 1, MAX_WAIT_FRAMES)):
        if key in args and (type(args[key]) is not int or not low <= args[key] <= high):
            raise RuntimeErrorDetail("invalid_args", f"{where} {key} requires an integer {low} through {high}")
    if "bordered" in args and type(args["bordered"]) is not bool:
        raise RuntimeErrorDetail("invalid_args", f"{where} bordered requires a boolean")
    if "text" in args:
        text = args["text"]
        # The plugin counts UTF-8 bytes; typed characters only, Return or Backspace stay key gestures.
        if (type(text) is not str or not 1 <= len(text.encode("utf-8")) <= MAX_TEXT_BYTES
                or any(ord(c) < 0x20 or ord(c) == 0x7F for c in text)):
            raise RuntimeErrorDetail("invalid_args", f"{where} text requires 1 through {MAX_TEXT_BYTES} UTF-8 bytes without control characters")
    if action == "wheel" and args["wheel"] == 0:
        raise RuntimeErrorDetail("invalid_args", f"{where} wheel requires a nonzero step")


def validate(op, args):
    if not isinstance(args, dict):
        raise RuntimeErrorDetail("invalid_args", op + " requires an object")
    token = args.get("token")
    if not isinstance(token, str) or re.fullmatch(UUID_PATTERN, token) is None:
        raise RuntimeErrorDetail("invalid_args", op + " requires a canonical lowercase UUID token")
    if op == "read_pointer":
        if set(args) != {"token"}:
            raise RuntimeErrorDetail("invalid_args", "read_pointer requires exactly token")
        return
    action = args.get("action")
    if action not in ACTIONS:
        raise RuntimeErrorDetail("invalid_args", "native_pointer action requires one of " + ", ".join(ACTIONS))
    check("native_pointer", action, args, {"token", "action"})
    if action != "sequence":
        return
    steps = args["steps"]
    if not isinstance(steps, list) or not 1 <= len(steps) <= MAX_STEPS:
        raise RuntimeErrorDetail("invalid_args", f"native_pointer sequence requires 1 through {MAX_STEPS} steps")
    for index, step in enumerate(steps):
        where = f"native_pointer sequence step {index}"
        if not isinstance(step, dict) or step.get("action") not in STEP_ACTIONS:
            raise RuntimeErrorDetail("invalid_args", f"{where} requires an action of " + ", ".join(STEP_ACTIONS))
        check(where, step["action"], step, {"action"})
