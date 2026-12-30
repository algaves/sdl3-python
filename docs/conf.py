"""Sphinx configuration for py-sdl3."""

import sys
from pathlib import Path

# Make the in-tree package importable so autodoc can introspect sdl3.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "src"))

project = "py-sdl3"
release = "0.1.0"
version = "0.1"
copyright = "2026, py-sdl3 contributors"
author = "py-sdl3 contributors"

extensions = [
    "sphinx.ext.autodoc",
    "sphinx.ext.napoleon",
    "sphinx.ext.intersphinx",
]

# Read the Docs theme (installed via the `docs` extra / .venv-docs).
html_theme = "sphinx_rtd_theme"
html_theme_options = {
    "collapse_navigation": False,
    "navigation_depth": 3,
    "sticky_navigation": True,
    "prev_next_buttons_location": "both",
}
html_title = f"py-sdl3 {release}"

exclude_patterns = ["_build"]

autodoc_member_order = "bysource"
autodoc_typehints = "description"

intersphinx_mapping = {
    "python": ("https://docs.python.org/3", None),
}
