"""Où sont les polices, et où va ce qu'on fabrique."""
from pathlib import Path

ICI = Path(__file__).resolve().parent.parent
SOURCES = ICI / "art/fonts"
UI = ICI / "firmware/ui"
