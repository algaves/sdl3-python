Development
===========

This page describes how to work on sdl3-python itself: environments, checks,
tooling, and how versions are kept compatible.

Development environments
------------------------

The project is developed with `uv <https://docs.astral.sh/uv/>`__. Because
sdl3-python supports Python 3.8 up to free-threaded 3.15, it is normal to keep
more than one environment:

.. code-block:: console

   uv venv --python 3.8 .venv          # minimum supported interpreter
   uv pip install --python .venv/bin/python -e ".[dev]"
   uv venv --python 3.15 .venv-docs    # docs tooling (needs Sphinx >= 9)
   uv pip install --python .venv-docs/bin/python -e ".[docs]"

``-e .`` runs the custom ``build_ext`` (see :doc:`architecture`), which
configures CMake, builds SDL3 3.4.22 statically, and links the native package
initializer into ``src/sdl3/__init__<EXT_SUFFIX>``.

Checks
------

.. code-block:: console

   ruff check .            # lint
   ruff format --check .   # formatting
   mypy                    # strict type-checking of src/sdl3
   pytest                  # test suite (dummy drivers set by the tests)

All three Python linters are configured in ``pyproject.toml`` and target the
minimum supported version (Ruff infers it from ``requires-python``; mypy sets
``python_version = "3.8"`` explicitly).

The test suite exercises init/quit, windows, renderers, events, audio devices,
and joysticks against the dummy video/audio drivers. ``test_free_threading.py``
runs concurrent stress tests and skips itself automatically on GIL-enabled
interpreters.

C tooling
---------

The C sources under ``src/native/`` are formatted and analyzed with Clang;
both tools read their configuration from the repository root:

.. code-block:: console

   clang-format -i src/native/*.c src/native/*.h
   clang-tidy -p . src/native/*.c

CMake exports ``compile_commands.json`` into the build directory and the
repo-root ``compile_commands.json`` symlink points at it. The clang-tidy
check set is tuned for C against the CPython C API (no ``modernize-*``);
intentional prunings are documented in ``.clang-tidy``, and one-off
exceptions use ``NOLINTNEXTLINE`` with a reason. For compiler warnings,
``clang -Wall -Wextra -std=c11`` against the current interpreter's headers is
kept clean.

Python and platform compatibility
---------------------------------

Python 3.8 is the supported floor (it is the last CPython with official
Windows 7 support; SDL3 itself still supports Windows XP and newer). One code
base serves every version:

* CMake injects ``PYSDL3_PY_VERSION`` (``major * 100 + minor``, e.g. ``308``)
  and exactly one ``PYSDL3_OS_*`` macro as compile definitions.
* ``src/native/common.h`` provides fallbacks when CMake is not driving the
  build (IDEs, standalone compiles) and a ``#error`` mismatch guard so a stale
  CMake cache configured for a different interpreter fails loudly.
* Version-dependent C API code uses ``PYSDL3_PY_AT_LEAST`` /
  ``PYSDL3_PY_BEFORE`` and lives only in ``common.h``/``common.c`` (the
  ``Py_NewRef``, ``PyModule_AddObjectRef``, and module-bound heap-type shims)
  plus the ``Py_mod_*`` slot guards in ``module.c``.

Free-threading is declared through ``Py_mod_gil`` on 3.13+ builds; the module
lock discipline (SDL calls under a single lock, Python allocations and error
raising outside it) is the same everywhere, so GIL builds and ``3.14t``/``3.15t``
builds share one implementation. Subinterpreters are rejected where the slot
exists (3.12+); SDL state is process-global.

CI
--

``.github/workflows/tests.yml`` runs:

* lint job (Ruff check/format, mypy strict),
* a Clang job (``clang-format --dry-run --Werror`` and ``clang-tidy``),
* the test suite on CPython 3.10–3.15 (``ubuntu-24.04``),
* legacy 3.8/3.9 jobs installed through uv,
* a Windows job on Python 3.8 (exercises the MSVC/multi-config build path;
  libpng/FreeType come from vcpkg),
* free-threaded 3.14t/3.15t jobs, including an assertion that importing
  ``sdl3`` keeps the GIL disabled.

The Linux jobs install the SDL build dependencies, including ``libpng-dev``
and ``libfreetype-dev`` for the default satellite modules.

``.github/workflows/docs.yml`` builds the Sphinx documentation with warnings
treated as errors on every pull request and push to ``main``, and deploys the
built HTML to GitHub Pages from ``main`` (or a manual dispatch on ``main``).
The repository's Pages source must be set to **GitHub Actions**.

Building the docs
-----------------

The documentation uses Sphinx with the
`Sphinx Read the Docs theme <https://sphinx-rtd-theme.readthedocs.io/>`__
(``html_theme = "sphinx_rtd_theme"`` in ``docs/conf.py``). Autodoc imports the
real extension, so build the docs with an interpreter that has a matching
in-tree extension (e.g. 3.15 in ``.venv-docs``):

.. code-block:: console

   make -C docs html        # static build into docs/_build/html
   make -C docs livehtml    # live-reloading server at http://127.0.0.1:8000

The ``docs/Makefile`` prefers ``.venv-docs``, then ``.venv``, then PATH.
