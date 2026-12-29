"""Sphinx configuration for py-sdl3."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path("../src").resolve()))

project = "py-sdl3"
release = "0.1.0"

extensions = [
    "sphinx.ext.autodoc",
    "sphinx.ext.napoleon",
    "sphinx.ext.intersphinx",
]

html_theme = "sphinx_rtd_theme"

autodoc_member_order = "bysource"
autodoc_typehints = "description"

intersphinx_mapping = {
    "python": ("https://docs.python.org/3", None),
}
