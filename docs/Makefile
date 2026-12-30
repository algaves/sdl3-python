# Minimal makefile for Sphinx documentation

SPHINXOPTS    ?=
SOURCEDIR     = .
BUILDDIR      = _build

# Prefer the project venv so targets work without activating it.
VENV := $(abspath ../.venv)
ifneq (,$(wildcard $(VENV)/bin/sphinx-build))
  SPHINXBUILD ?= $(VENV)/bin/sphinx-build
endif
ifneq (,$(wildcard $(VENV)/bin/sphinx-autobuild))
  SPHINXAUTOBUILD ?= $(VENV)/bin/sphinx-autobuild
endif
SPHINXBUILD   ?= sphinx-build
SPHINXAUTOBUILD ?= sphinx-autobuild

# Live-reload server for editing the docs:
#   make -C docs livehtml
# Change SPHINXAUTOBUILD_OPTS to tweak the server, e.g. HOST=0.0.0.0 PORT=8000.
SPHINXAUTOBUILD ?= sphinx-autobuild
AUTOBUILDOPTS   ?= --host $(HOST) --port $(PORT) \
                   --ignore $(BUILDDIR) \
                   --ignore *.pyc \
                   --ignore .venv \
                   --watch ../src/sdl3 \
                   --watch ../examples
HOST            ?= 127.0.0.1
PORT            ?= 8000

.PHONY: help html livehtml Makefile

help:
	@$(SPHINXBUILD) -M help "$(SOURCEDIR)" "$(BUILDDIR)" $(SPHINXOPTS) $(O)

html:
	@$(SPHINXBUILD) -M html "$(SOURCEDIR)" "$(BUILDDIR)" $(SPHINXOPTS) $(O)

livehtml:
	@$(SPHINXAUTOBUILD) $(AUTOBUILDOPTS) "$(SOURCEDIR)" "$(BUILDDIR)/html" $(SPHINXOPTS) $(O)

%: Makefile
	@$(SPHINXBUILD) -M $@ "$(SOURCEDIR)" "$(BUILDDIR)" $(SPHINXOPTS) $(O)
