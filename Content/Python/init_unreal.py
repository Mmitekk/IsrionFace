# Copyright (c) 2026 Isrion Team. All Rights Reserved.
"""Auto-executed by Unreal Engine 5.9 PythonScriptPlugin when IsrionFace plugin loads.

Registers the plugin's native UE 5.9 Agent Skill(s) for AI Assistant and ModelContextProtocol.
"""

import unreal

try:
    from isrion_face import skills  # noqa: F401
    unreal.log("[IsrionFace] Registered UE 5.9 Agent Skill(s) for AI Assistant & MCP.")
except Exception as exc:
    # Safe fallback if ToolsetRegistry / AIAssistant is disabled in a project.
    unreal.log_warning(f"[IsrionFace] Agent Skill auto-registration skipped: {exc}")
