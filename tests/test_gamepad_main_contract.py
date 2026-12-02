#!/usr/bin/env python3
"""Static contracts for the gamepad application main task."""

from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[1]


def function_body(source: str, name: str) -> str:
    match = re.search(rf"\b{re.escape(name)}\s*\([^;]*?\)\s*\{{", source)
    if not match:
        raise AssertionError(f"function not found: {name}")
    start = match.end() - 1
    depth = 0
    for index in range(start, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[start + 1:index]
    raise AssertionError(f"function is unterminated: {name}")


class GamepadMainContractTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.main = (ROOT / "main/main.c").read_text(encoding="utf-8")

    def test_callbacks_only_enqueue(self) -> None:
        for name in ("on_key", "on_gamepad_event"):
            body = function_body(self.main, name)
            self.assertIn("xQueueSend(", body)
            self.assertNotIn("gamepad_ui_", body)
            self.assertNotIn("gamepad_hid_command(", body)
            self.assertNotIn("bsp_lvgl_", body)

    def test_app_task_dispatches_by_mode(self) -> None:
        body = function_body(self.main, "app_task")
        self.assertIn("gamepad_ui_event(", body)
        self.assertIn("menu_key(", body)
        self.assertIn("gamepad_key(", body)
        self.assertIn("ms_key(", body)
        self.assertIn("ms_tick(", body)

    def test_gamepad_key_owns_ui_and_ble_commands(self) -> None:
        body = function_body(self.main, "gamepad_key")
        self.assertIn("gamepad_ui_key(", body)
        self.assertIn("gamepad_hid_command(", body)


if __name__ == "__main__":
    unittest.main()
