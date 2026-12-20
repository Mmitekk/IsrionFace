# Copyright (c) 2026 Isrion Team. All Rights Reserved.
"""Importing this package registers all IsrionFace @agent_skill classes."""

from isrion_face.skills import isrion_face_rig_skill  # noqa: F401


def reload_skills() -> bool:
    """Hot-reload SKILL.md instructions from Plugins/IsrionFace/Skills/ into the live UE 5.9 UAgentSkill CDO."""
    return isrion_face_rig_skill.reload_from_disk()
