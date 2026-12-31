"""Sphinx configuration for sdl3-python."""

import os
import sys
from pathlib import Path

# sdl3 is a native package initializer with a PEP 561 ``__init__.pyi`` stub.
# Sphinx 9+ otherwise executes the stub instead of importing the compiled
# module, so tell autodoc to import the real extension.
os.environ.setdefault("SPHINX_AUTODOC_IGNORE_NATIVE_MODULE_TYPE_STUBS", "1")

# Make the in-tree package importable so autodoc can introspect sdl3.
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "src"))

project = "sdl3-python"
release = "2026a0"
version = "2026a0"
copyright = "2026, sdl3-python contributors"
author = "sdl3-python contributors"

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
html_title = f"sdl3-python {release}"

exclude_patterns = ["_build"]

autodoc_member_order = "bysource"
autodoc_typehints = "description"

intersphinx_mapping = {
    "python": ("https://docs.python.org/3", None),
}
