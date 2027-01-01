from __future__ import annotations

import os

from . import Renderer, Texture
from . import Surface as Surface

def load(path: str | os.PathLike[str]) -> Surface: ...
def load_texture(renderer: Renderer, path: str | os.PathLike[str]) -> Texture: ...
def save_png(surface: Surface, path: str | os.PathLike[str]) -> None: ...
