# Copyright (c) 2026 Isrion Team. All Rights Reserved.
"""Native UE 5.9 Agent Skill for IsrionFace (AI Assistant & ModelContextProtocol).

Dynamically loads description & instructions from Plugins/IsrionFace/Skills/isrion-face-rig/SKILL.md
so updating the skill from GitHub (via the 'Update Skill' button in Isrion Face panel) takes effect
immediately without restarting Unreal Editor.
"""

from pathlib import Path
import re
import unreal

from toolset_registry.agent_skill import agent_skill


_DEFAULT_DESCRIPTION = (
    "Adds basic facial animation (Variant C monolithic eyelid blink, 3D alpha eyelashes, "
    "clean lip split, purged mouth cavity, sculpted teeth/gums/tongue, and 9 standard Morph Targets) "
    "to any Tripo 3D character in UE 5.9 and wires it to the IsrionFace plugin materials & FaceProfile. "
    "Apply whenever the user asks to rig/prepare a character's face, blinking, eyelashes, mouth, teeth, or lip-sync."
)


def _get_skill_dir() -> Path:
    # .../Plugins/IsrionFace/Content/Python/isrion_face/skills/isrion_face_rig_skill.py -> .../Plugins/IsrionFace
    plugin_root = Path(__file__).resolve().parents[4]
    return plugin_root / "Skills" / "isrion-face-rig"


def _load_skill_markdown() -> tuple[str, str]:
    skill_dir = _get_skill_dir()
    skill_md = skill_dir / "SKILL.md"
    scripts_dir = skill_dir / "scripts"

    if not skill_md.is_file():
        return (
            _DEFAULT_DESCRIPTION,
            f"SKILL.md not found at {skill_md}. Click 'Обновить скилл' in Tools -> Isrion Face.",
        )

    raw = skill_md.read_text(encoding="utf-8")
    desc = _DEFAULT_DESCRIPTION
    body = raw

    fm_match = re.match(r"^---\s*\r?\n(.*?)\r?\n---\s*\r?\n(.*)$", raw, flags=re.DOTALL)
    if fm_match:
        fm_text = fm_match.group(1)
        body = fm_match.group(2).strip()
        d_match = re.search(r"^description:\s*(.+)$", fm_text, flags=re.MULTILINE)
        if d_match:
            desc = d_match.group(1).strip().strip('"').strip("'")

    # Inject concrete local script paths so the in-editor AI Assistant can execute them directly
    header = (
        f"[IsrionFace Skill Path]\n"
        f"- Skill folder: {skill_dir}\n"
        f"- Blender scripts folder: {scripts_dir}\n"
        f"- Inside UE 5.9 AI Assistant: run UE operations directly via Python/MCP tools and invoke Blender headless via subprocess.\n\n"
    )
    return desc, header + body


_INIT_DESC, _INIT_INSTRUCTIONS = _load_skill_markdown()


@agent_skill
class IsrionFaceRigSkill(unreal.AgentSkill):
    """Adds basic facial animation (Variant C blink, 3D alpha eyelashes, clean mouth cavity, teeth, tongue, and 9 Morph Targets) to Tripo 3D characters and wires IsrionFace materials and FaceProfile. Apply whenever preparing a character face, eyes, eyelashes, mouth, teeth, or lip-sync."""

    instructions = _INIT_INSTRUCTIONS


def reload_from_disk() -> bool:
    """Reload SKILL.md from disk into the registered IsrionFaceRigSkill CDO."""
    try:
        desc, instr = _load_skill_markdown()
        cdo = IsrionFaceRigSkill.get_default_object()
        cdo.set_editor_property("description", desc)
        cdo.set_editor_property("instructions", instr)
        unreal.log(f"[IsrionFace] Reloaded IsrionFaceRigSkill from {_get_skill_dir()} ({len(instr)} chars).")
        return True
    except Exception as exc:
        unreal.log_error(f"[IsrionFace] Failed to reload IsrionFaceRigSkill: {exc}")
        return False


# Ensure CDO gets exact frontmatter description on initial load too
reload_from_disk()
