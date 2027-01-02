cmake_minimum_required(VERSION 3.16)
project(sdl3-python C)

# For clang-tidy / IDE tooling: emits compile_commands.json in the build dir.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# scikit-build-core's inplace editable mode (pyproject.toml) configures in the
# source tree. Keep the downloads under build/; the extension is placed in
# src/sdl3 near the end of this file.
set(_pysdl3_inplace OFF)
if(SKBUILD_STATE STREQUAL "editable" AND CMAKE_CURRENT_BINARY_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(_pysdl3_inplace ON)
  # A cache entry, or FetchContent's own default (root _deps/) wins when the
  # source tree already has a CMakeCache.txt. A user's -D still takes priority.
  set(FETCHCONTENT_BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/_deps" CACHE PATH "Downloaded sources")
endif()

find_package(Python COMPONENTS Interpreter Development.Module QUIET)

if(NOT PYTHON_EXECUTABLE)
  if(Python_EXECUTABLE)
    set(PYTHON_EXECUTABLE "${Python_EXECUTABLE}")
  else()
    set(PYTHON_EXECUTABLE python3)
  endif()
endif()
if(NOT PYTHON_INCLUDE_DIR)
  if(Python_INCLUDE_DIRS)
    set(PYTHON_INCLUDE_DIR "${Python_INCLUDE_DIRS}")
  else()
    execute_process(
      COMMAND "${PYTHON_EXECUTABLE}" -c "import sysconfig; print(sysconfig.get_path('include'))"
      OUTPUT_VARIABLE PYTHON_INCLUDE_DIR
      OUTPUT_STRIP_TRAILING_WHITESPACE
    )
  endif()
endif()
if(NOT EXT_SUFFIX)
  if(Python_SOABI)
    if(WIN32)
      set(EXT_SUFFIX ".${Python_SOABI}.pyd")
    else()
      set(EXT_SUFFIX ".${Python_SOABI}.so")
    endif()
  else()
    execute_process(
      COMMAND "${PYTHON_EXECUTABLE}" -c "import sysconfig; print(sysconfig.get_config_var('EXT_SUFFIX') or '.so')"
      OUTPUT_VARIABLE EXT_SUFFIX
      OUTPUT_STRIP_TRAILING_WHITESPACE
    )
  endif()
endif()

if(Python_VERSION)
  set(PYTHON_VERSION "${Python_VERSION}")
else()
  execute_process(
    COMMAND "${PYTHON_EXECUTABLE}" -c "import sys; print('%d.%d.%d' % sys.version_info[:3])"
    OUTPUT_VARIABLE PYTHON_VERSION
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE PYTHON_VERSION_RESULT
  )
  if(NOT PYTHON_VERSION_RESULT EQUAL 0)
    message(FATAL_ERROR "Could not determine the running Python version")
  endif()
endif()

# Numeric encoding: major * 100 + minor, e.g. 3.8 -> 308, 3.14 -> 314.
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)" _ "${PYTHON_VERSION}")
math(EXPR PYSDL3_PY_VERSION "${CMAKE_MATCH_1} * 100 + ${CMAKE_MATCH_2}")

# Platform: exactly one OS macro is defined to 1.
if(WIN32)
  set(PYSDL3_OS_DEFINE PYSDL3_OS_WINDOWS)
elseif(APPLE AND NOT IOS)
  set(PYSDL3_OS_DEFINE PYSDL3_OS_MACOS)
elseif(EMSCRIPTEN)
  set(PYSDL3_OS_DEFINE PYSDL3_OS_EMSCRIPTEN)
elseif(ANDROID)
  set(PYSDL3_OS_DEFINE PYSDL3_OS_ANDROID)
elseif(UNIX)
  set(PYSDL3_OS_DEFINE PYSDL3_OS_UNIX)
endif()

if(Python_Development.Module_FOUND AND Python_INCLUDE_DIRS)
  set(PYTHON_HEADER_DIR "${Python_INCLUDE_DIRS}")
elseif(EXISTS "${PYTHON_INCLUDE_DIR}/Python.h")
  set(PYTHON_HEADER_DIR "${PYTHON_INCLUDE_DIR}")
else()
  # Keyed by interpreter version: a reused build dir must never pick up another
  # Python's headers, which would silently mix an ABI with the wrong pyconfig.h.
  set(PYTHON_HEADERS_ROOT "${CMAKE_BINARY_DIR}/python-headers")
  set(PYTHON_ARCHIVE "${PYTHON_HEADERS_ROOT}/Python-${PYTHON_VERSION}.tgz")
  set(PYTHON_HEADER_DIR "${PYTHON_HEADERS_ROOT}/Python-${PYTHON_VERSION}/Include")
  if(NOT EXISTS "${PYTHON_HEADER_DIR}/Python.h")
    file(MAKE_DIRECTORY "${PYTHON_HEADERS_ROOT}")
    if(NOT EXISTS "${PYTHON_ARCHIVE}")
      file(DOWNLOAD
        "https://www.python.org/ftp/python/${PYTHON_VERSION}/Python-${PYTHON_VERSION}.tgz"
        "${PYTHON_ARCHIVE}"
        STATUS DOWNLOAD_STATUS
      )
      list(GET DOWNLOAD_STATUS 0 DOWNLOAD_CODE)
      if(NOT DOWNLOAD_CODE EQUAL 0)
        message(FATAL_ERROR "Failed to download Python headers: ${DOWNLOAD_STATUS}")
      endif()
    endif()
    execute_process(
      COMMAND "${CMAKE_COMMAND}" -E tar xzf "${PYTHON_ARCHIVE}" "Python-${PYTHON_VERSION}/Include"
      WORKING_DIRECTORY "${PYTHON_HEADERS_ROOT}"
      RESULT_VARIABLE EXTRACT_RESULT
    )
    if(NOT EXTRACT_RESULT EQUAL 0)
      message(FATAL_ERROR "Failed to extract Python headers")
    endif()
    file(COPY "${PYTHON_INCLUDE_DIR}/pyconfig.h" DESTINATION "${PYTHON_HEADER_DIR}")
  endif()
endif()

option(PYSDL3_SHARED_SDL "Build and bundle SDL3 as a shared library instead of linking statically" OFF)

if(EMSCRIPTEN)
  # Pyodide / WebAssembly targets Python 3.10+ only.
  if(PYSDL3_PY_VERSION LESS 310)
    message(FATAL_ERROR "Pyodide / Emscripten builds require Python 3.10 or newer (got ${PYTHON_VERSION})")
  endif()
  if(PYSDL3_SHARED_SDL)
    message(FATAL_ERROR "PYSDL3_SHARED_SDL is not supported on Emscripten/Pyodide builds")
  endif()
  # Safe defaults for Pyodide/Emscripten builds.
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  if(NOT DEFINED PYSDL3_WITH_TTF)
    set(PYSDL3_WITH_TTF OFF CACHE BOOL "Build the sdl3.ttf module (SDL3_ttf)" FORCE)
  endif()
  if(NOT DEFINED PYSDL3_WITH_NET)
    set(PYSDL3_WITH_NET OFF CACHE BOOL "Build the sdl3.net module (SDL3_net)" FORCE)
  endif()
  if(NOT DEFINED PYSDL3_WITH_SHADERCROSS)
    set(PYSDL3_WITH_SHADERCROSS OFF CACHE BOOL "Build the sdl3.shadercross module (SDL_shadercross)" FORCE)
  endif()
endif()

if(ANDROID)
  # Safe defaults for Android (Pydroid 3 / Termux / NDK) builds.
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  if(NOT DEFINED PYSDL3_WITH_TTF)
    set(PYSDL3_WITH_TTF OFF CACHE BOOL "Build the sdl3.ttf module (SDL3_ttf)" FORCE)
  endif()
  if(NOT DEFINED PYSDL3_WITH_SHADERCROSS)
    set(PYSDL3_WITH_SHADERCROSS OFF CACHE BOOL "Build the sdl3.shadercross module (SDL_shadercross)" FORCE)
  endif()
endif()

include(FetchContent)
if(PYSDL3_SHARED_SDL)
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
else()
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
endif()
# SDL3 only applies PIC to its shared target; the static lib needs it too to link into a MODULE.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_TOOLS OFF CACHE BOOL "" FORCE)
# libXss (screensaver inhibit) is not needed; SDL dlopens the lib at runtime
# when available, so this only drops optional screensaver-inhibit support.
set(SDL_X11_XSCRNSAVER OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
  SDL3
  URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
)
FetchContent_MakeAvailable(SDL3)

# Satellite libraries: built statically and linked into the same extension so
# they share the single SDL3 instance (SDL state is process-global). Each can
# be turned off with -DPYSDL3_WITH_<MODULE>=OFF; the corresponding Python
# module then reports that it is not available in this build.
option(PYSDL3_WITH_IMAGE "Build the sdl3.image module (SDL3_image)" ON)
option(PYSDL3_WITH_TTF "Build the sdl3.ttf module (SDL3_ttf)" ON)
option(PYSDL3_WITH_MIXER "Build the sdl3.mixer module (SDL3_mixer)" ON)
option(PYSDL3_WITH_NET "Build the sdl3.net module (SDL3_net)" ON)
option(PYSDL3_WITH_SHADERCROSS "Build the sdl3.shadercross module (SDL_shadercross)" OFF)
option(PYSDL3_WITH_SOUND "Build the sdl3.sound module (SDL_sound)" OFF)
option(PYSDL3_WITH_GFX "Build the sdl3.gfx module (community port of SDL_gfx)" OFF)

# Opt-in codecs and text features of the satellite libraries. All default to OFF
# so the published wheels stay small and free of extra dependencies. Each one is
# forced into the matching SDL* cache variable on every configure, so turning an
# option back OFF in an existing build directory takes effect. The SDL*_STRICT
# variables make a missing system library a configure error instead of a build
# that silently lacks the codec.
option(PYSDL3_IMAGE_WEBP "sdl3.image: WEBP (needs libwebp)" OFF)
option(PYSDL3_IMAGE_AVIF "sdl3.image: AVIF (needs libavif >= 1.0)" OFF)
option(PYSDL3_IMAGE_TIFF "sdl3.image: TIFF (needs libtiff)" OFF)
option(PYSDL3_IMAGE_JXL "sdl3.image: JPEG XL (needs libjxl)" OFF)
option(PYSDL3_MIXER_VORBIS "sdl3.mixer: Ogg Vorbis (built-in stb_vorbis)" OFF)
option(PYSDL3_MIXER_FLAC "sdl3.mixer: FLAC (built-in dr_flac)" OFF)
option(PYSDL3_MIXER_MP3 "sdl3.mixer: MP3 (built-in dr_mp3)" OFF)
option(PYSDL3_MIXER_OPUS "sdl3.mixer: Opus (needs opusfile)" OFF)
option(PYSDL3_TTF_HARFBUZZ "sdl3.ttf: HarfBuzz text shaping (needs harfbuzz)" OFF)
option(PYSDL3_TTF_PLUTOSVG "sdl3.ttf: SVG color emoji (needs plutosvg and plutovg)" OFF)

if(PYSDL3_SHARED_SDL)
  set(BUILD_SHARED_LIBS ON)
else()
  set(BUILD_SHARED_LIBS OFF)
endif()
set(BUILD_TESTING OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Prefer CMake's Find modules over installed *Config.cmake files for the
# satellite dependencies: distro config packages sometimes reference missing
# static archives (e.g. ZLIB::ZLIBSTATIC) that break SDL_image's libpng lookup.
if(DEFINED CMAKE_FIND_PACKAGE_PREFER_CONFIG)
  set(_pysdl3_had_prefer_config 1)
else()
  set(_pysdl3_had_prefer_config 0)
endif()
set(_pysdl3_prefer_config "${CMAKE_FIND_PACKAGE_PREFER_CONFIG}")
set(CMAKE_FIND_PACKAGE_PREFER_CONFIG OFF)

if(PYSDL3_WITH_IMAGE)
  set(SDLIMAGE_VENDORED OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_SAMPLES OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_TESTS OFF CACHE BOOL "" FORCE)
  set(SDLIMAGE_INSTALL OFF CACHE BOOL "" FORCE)
  # Built-in codecs stay on (BMP, GIF, JPG via stb, SVG via nanosvg, TGA, ...);
  # libpng comes from the system. Formats needing other third-party libraries
  # are opt-in (PYSDL3_IMAGE_*).
  set(SDLIMAGE_PNG ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_PNG_LIBPNG ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_JPG ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_BACKEND_STB ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_GIF ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_SVG ON CACHE BOOL "" FORCE)
  set(SDLIMAGE_WEBP "${PYSDL3_IMAGE_WEBP}" CACHE BOOL "" FORCE)
  set(SDLIMAGE_TIF "${PYSDL3_IMAGE_TIFF}" CACHE BOOL "" FORCE)
  set(SDLIMAGE_AVIF "${PYSDL3_IMAGE_AVIF}" CACHE BOOL "" FORCE)
  set(SDLIMAGE_JXL "${PYSDL3_IMAGE_JXL}" CACHE BOOL "" FORCE)
  if(PYSDL3_IMAGE_WEBP OR PYSDL3_IMAGE_TIFF OR PYSDL3_IMAGE_AVIF OR PYSDL3_IMAGE_JXL)
    set(SDLIMAGE_STRICT ON)
  endif()
  set(SDLIMAGE_ANI OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    SDL3_image
    URL https://github.com/libsdl-org/SDL_image/releases/download/release-3.4.10/SDL3_image-3.4.10.tar.gz
  )
  FetchContent_MakeAvailable(SDL3_image)
  unset(SDLIMAGE_STRICT)
endif()

if(PYSDL3_WITH_TTF)
  set(SDLTTF_VENDORED OFF CACHE BOOL "" FORCE)
  set(SDLTTF_SAMPLES OFF CACHE BOOL "" FORCE)
  set(SDLTTF_TESTS OFF CACHE BOOL "" FORCE)
  set(SDLTTF_INSTALL OFF CACHE BOOL "" FORCE)
  set(SDLTTF_HARFBUZZ "${PYSDL3_TTF_HARFBUZZ}" CACHE BOOL "" FORCE)
  set(SDLTTF_PLUTOSVG "${PYSDL3_TTF_PLUTOSVG}" CACHE BOOL "" FORCE)
  if(PYSDL3_TTF_HARFBUZZ OR PYSDL3_TTF_PLUTOSVG)
    set(SDLTTF_STRICT ON)
  endif()
  FetchContent_Declare(
    SDL3_ttf
    URL https://github.com/libsdl-org/SDL_ttf/releases/download/release-3.2.2/SDL3_ttf-3.2.2.tar.gz
  )
  FetchContent_MakeAvailable(SDL3_ttf)
  unset(SDLTTF_STRICT)
endif()

if(PYSDL3_WITH_MIXER)
  set(SDLMIXER_VENDORED OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_TESTS OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_INSTALL OFF CACHE BOOL "" FORCE)
  # Only the decoders implemented in-tree are on by default. Vorbis, FLAC and MP3
  # are also in-tree but opt-in (PYSDL3_MIXER_*); only Opus needs a library.
  set(SDLMIXER_WAVE ON CACHE BOOL "" FORCE)
  set(SDLMIXER_AIFF ON CACHE BOOL "" FORCE)
  set(SDLMIXER_VOC ON CACHE BOOL "" FORCE)
  set(SDLMIXER_AU ON CACHE BOOL "" FORCE)
  set(SDLMIXER_FLAC "${PYSDL3_MIXER_FLAC}" CACHE BOOL "" FORCE)
  set(SDLMIXER_FLAC_LIBFLAC OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_MP3 "${PYSDL3_MIXER_MP3}" CACHE BOOL "" FORCE)
  set(SDLMIXER_MP3_MPG123 OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_MOD OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_MIDI OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_GME OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_OPUS "${PYSDL3_MIXER_OPUS}" CACHE BOOL "" FORCE)
  set(SDLMIXER_VORBIS_STB "${PYSDL3_MIXER_VORBIS}" CACHE BOOL "" FORCE)
  set(SDLMIXER_VORBIS_VORBISFILE OFF CACHE BOOL "" FORCE)
  set(SDLMIXER_WAVPACK OFF CACHE BOOL "" FORCE)
  if(PYSDL3_MIXER_OPUS)
    set(SDLMIXER_STRICT ON)
  endif()
  FetchContent_Declare(
    SDL3_mixer
    URL https://github.com/libsdl-org/SDL_mixer/releases/download/release-3.2.6/SDL3_mixer-3.2.6.tar.gz
  )
  FetchContent_MakeAvailable(SDL3_mixer)
  unset(SDLMIXER_STRICT)
endif()

if(PYSDL3_WITH_NET)
  set(SDLNET_SAMPLES OFF CACHE BOOL "" FORCE)
  set(SDLNET_TESTS OFF CACHE BOOL "" FORCE)
  set(SDLNET_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    SDL3_net
    URL https://github.com/libsdl-org/SDL_net/releases/download/release-3.2.0/SDL3_net-3.2.0.tar.gz
  )
  FetchContent_MakeAvailable(SDL3_net)
endif()

if(_pysdl3_had_prefer_config)
  set(CMAKE_FIND_PACKAGE_PREFER_CONFIG "${_pysdl3_prefer_config}")
else()
  unset(CMAKE_FIND_PACKAGE_PREFER_CONFIG)
endif()

# SDL_sound's decoders are compiled into a target of our own instead of through
# its CMakeLists.txt, which requires an installed SDL3 (find_package). Only
# permissively licensed decoders are listed: MIDI (TiMidity: Artistic/LGPL/GPL)
# and Shorten (written from the shorten codebase, license not confirmed to be
# permissive) are left out, as are RAW (needs a caller-supplied format) and
# CoreAudio.
if(PYSDL3_WITH_SOUND)
  if(CMAKE_VERSION VERSION_LESS 3.18)
    message(FATAL_ERROR "PYSDL3_WITH_SOUND requires CMake 3.18 or newer")
  endif()
  # SOURCE_SUBDIR names a directory that does not exist: download only.
  FetchContent_Declare(
    SDL3_sound # tag v3.2.0
    URL https://github.com/icculus/SDL_sound/archive/49b3fad05c70c4f0eeb2a10055dee7a633d86cda.tar.gz
    SOURCE_SUBDIR pysdl3-no-cmake
  )
  FetchContent_MakeAvailable(SDL3_sound)
  set(_snd "${sdl3_sound_SOURCE_DIR}/src")
  set(_snd_sources)
  foreach(_name IN ITEMS "" _aiff _au _flac _modplug _mp3 _voc _vorbis _wav)
    list(APPEND _snd_sources "${_snd}/SDL_sound${_name}.c")
  endforeach()
  foreach(_name IN ITEMS fastmix load_669 load_amf load_ams load_dbm load_dmf load_dsm load_far
                         load_gdm load_it load_mdl load_med load_mod load_mt2 load_mtm load_okt
                         load_psm load_ptm load_s3m load_stm load_ult load_umx load_xm mmcmp
                         modplug snd_dsp snd_flt snd_fx sndfile sndmix)
    list(APPEND _snd_sources "${_snd}/libmodplug/${_name}.c")
  endforeach()
  add_library(pysdl3_sound STATIC ${_snd_sources})
  target_include_directories(pysdl3_sound
    PUBLIC "${sdl3_sound_SOURCE_DIR}/include"
    PRIVATE "${_snd}")
  if(PYSDL3_SHARED_SDL)
    target_link_libraries(pysdl3_sound PUBLIC SDL3::SDL3-shared)
  else()
    target_link_libraries(pysdl3_sound PUBLIC SDL3::SDL3-static)
  endif()
  set_target_properties(pysdl3_sound PROPERTIES C_VISIBILITY_PRESET hidden)
  # SDL_mixer builds its own copies of dr_mp3, dr_flac and stb_vorbis (with the
  # PYSDL3_MIXER_* codecs), of other versions and under the same names. Keep
  # these copies private: static for the dr libraries, renamed for stb_vorbis.
  target_compile_definitions(pysdl3_sound PRIVATE
    SOUND_SUPPORTS_MIDI=0 SOUND_SUPPORTS_SHN=0 SOUND_SUPPORTS_RAW=0 SOUND_SUPPORTS_COREAUDIO=0
    DRMP3_API=static DRFLAC_API=static)
  file(STRINGS "${_snd}/stb_vorbis.h" _stb_lines REGEX "^extern .*stb_vorbis_[a-z0-9_]+ *\\(")
  foreach(_line IN LISTS _stb_lines)
    string(REGEX MATCH "(stb_vorbis_[a-z0-9_]+) *\\(" _ "${_line}")
    target_compile_definitions(pysdl3_sound PRIVATE "${CMAKE_MATCH_1}=pysdl3snd_${CMAKE_MATCH_1}")
  endforeach()
  if(NOT MSVC)
    target_compile_options(pysdl3_sound PRIVATE -w) # third-party code
  endif()
endif()

# SDL_shadercross has no tagged releases; building it requires its large
# submodules (SPIRV-Cross, SPIRV-Tools, SPIRV-Headers, DXC), so it is opt-in.
if(PYSDL3_WITH_SHADERCROSS)
  set(SDLSHADERCROSS_VENDORED ON CACHE BOOL "" FORCE)
  set(SDLSHADERCROSS_CLI OFF CACHE BOOL "" FORCE)
  set(SDLSHADERCROSS_INSTALL OFF CACHE BOOL "" FORCE)
  set(SDLSHADERCROSS_TESTS OFF CACHE BOOL "" FORCE)
  set(SDLSHADERCROSS_SHARED OFF CACHE BOOL "" FORCE)
  set(SDLSHADERCROSS_STATIC ON CACHE BOOL "" FORCE)
  FetchContent_Declare(
    SDL3_shadercross
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_shadercross.git
    GIT_TAG main
    GIT_SHALLOW TRUE
    GIT_SUBMODULES_RECURSE TRUE
  )
  FetchContent_MakeAvailable(SDL3_shadercross)
endif()

# SDL3_gfx is a community port without releases, so it is opt-in and pinned to
# a reviewed commit. Its own CMakeLists.txt wants an installed SDL3: SOURCE_SUBDIR
# names a directory without one, which makes FetchContent only download. The
# sources are compiled by the pysdl3_gfx target below.
if(PYSDL3_WITH_GFX)
  if(CMAKE_VERSION VERSION_LESS 3.18)
    message(FATAL_ERROR "PYSDL3_WITH_GFX requires CMake 3.18 or newer")
  endif()
  FetchContent_Declare(
    SDL3_gfx
    GIT_REPOSITORY https://github.com/sabdul-khabir/SDL3_gfx.git
    GIT_TAG 0bbee988bb0caa3e98a9d78c7a2d106925c8275a
    SOURCE_SUBDIR sdl3-python-does-not-use-upstream-cmake
  )
  FetchContent_MakeAvailable(SDL3_gfx)
endif()

file(GLOB SDL3_NATIVE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/native/*.c")
add_library(pysdl3 MODULE ${SDL3_NATIVE_SOURCES})
target_include_directories(pysdl3 PRIVATE "${PYTHON_HEADER_DIR}")
if(Python_Development.Module_FOUND)
  target_link_libraries(pysdl3 PRIVATE Python::Module)
elseif(WIN32)
  execute_process(
    COMMAND "${PYTHON_EXECUTABLE}" -c "import os, sys; print(os.path.join(sys.base_prefix, 'libs'))"
    OUTPUT_VARIABLE PYTHON_LIBS_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
  )
  target_link_directories(pysdl3 PRIVATE "${PYTHON_LIBS_DIR}")
endif()
set(PYSDL3_SATELLITE_LIBS)
set(PYSDL3_SATELLITE_DEFS)
set(PYSDL3_SHARED_INSTALL_TARGETS)
if(PYSDL3_SHARED_SDL)
  set(PYSDL3_SDL3_TARGET SDL3::SDL3-shared)
  list(APPEND PYSDL3_SHARED_INSTALL_TARGETS SDL3-shared)
else()
  set(PYSDL3_SDL3_TARGET SDL3::SDL3-static)
endif()
if(PYSDL3_WITH_IMAGE)
  if(PYSDL3_SHARED_SDL)
    list(APPEND PYSDL3_SATELLITE_LIBS SDL3_image::SDL3_image-shared)
    list(APPEND PYSDL3_SHARED_INSTALL_TARGETS SDL3_image-shared)
  else()
    list(APPEND PYSDL3_SATELLITE_LIBS SDL3_image::SDL3_image-static)
  endif()
  list(APPEND PYSDL3_SATELLITE_DEFS PYSDL3_HAS_IMAGE=1)
endif()
if(PYSDL3_WITH_TTF)
  if(PYSDL3_SHARED_SDL)
    list(APPEND PYSDL3_SATELLITE_LIBS SDL3_ttf::SDL3_ttf-shared)
    list(APPEND PYSDL3_SHARED_INSTALL_TARGETS SDL3_ttf-shared)
  else()
    list(APPEND PYSDL3_SATELLITE_LIBS SDL3_ttf::SDL3_ttf-static)
  endif()
  list(APPEND PYSDL3_SATELLITE_DEFS PYSDL3_HAS_TTF=1)
endif()
if(PYSDL3_WITH_MIXER)
  if(PYSDL3_SHARED_SDL)
    list(APPEND PYSDL3_SATELLITE_LIBS SDL3_mixer::SDL3_mixer-shared)
    list(APPEND PYSDL3_SHARED_INSTALL_TARGETS SDL3_mixer-shared)
  else()
    list(APPEND PYSDL3_SATELLITE_LIBS SDL3_mixer::SDL3_mixer-static)
  endif()
  list(APPEND PYSDL3_SATELLITE_DEFS PYSDL3_HAS_MIXER=1)
endif()
if(PYSDL3_WITH_NET)
  if(PYSDL3_SHARED_SDL)
    list(APPEND PYSDL3_SATELLITE_LIBS SDL3_net::SDL3_net-shared)
    list(APPEND PYSDL3_SHARED_INSTALL_TARGETS SDL3_net-shared)
  else()
    list(APPEND PYSDL3_SATELLITE_LIBS SDL3_net::SDL3_net-static)
  endif()
  list(APPEND PYSDL3_SATELLITE_DEFS PYSDL3_HAS_NET=1)
endif()
if(PYSDL3_WITH_SOUND)
  list(APPEND PYSDL3_SATELLITE_LIBS pysdl3_sound)
  list(APPEND PYSDL3_SATELLITE_DEFS PYSDL3_HAS_SOUND=1)
endif()
if(PYSDL3_WITH_SHADERCROSS)
  list(APPEND PYSDL3_SATELLITE_LIBS SDL3_shadercross::SDL3_shadercross-static)
  list(APPEND PYSDL3_SATELLITE_DEFS PYSDL3_HAS_SHADERCROSS=1)
endif()
if(PYSDL3_WITH_GFX)
  add_library(pysdl3_gfx STATIC
    "${sdl3_gfx_SOURCE_DIR}/SDL3_gfxPrimitives.c"
    "${sdl3_gfx_SOURCE_DIR}/SDL3_rotozoom.c"
  )
  target_include_directories(pysdl3_gfx SYSTEM INTERFACE "${sdl3_gfx_SOURCE_DIR}")
  target_link_libraries(pysdl3_gfx PUBLIC ${PYSDL3_SDL3_TARGET})
  if(UNIX)
    target_link_libraries(pysdl3_gfx PUBLIC m)
  endif()
  # The sources define globals such as line(), pixel() and hline().
  set_target_properties(pysdl3_gfx PROPERTIES C_VISIBILITY_PRESET hidden)
  if(MSVC)
    target_compile_options(pysdl3_gfx PRIVATE /w)
  else()
    # -fwrapv: the ellipse code overflows int and needs the result to wrap.
    target_compile_options(pysdl3_gfx PRIVATE -w -fwrapv)
  endif()
  list(APPEND PYSDL3_SATELLITE_LIBS pysdl3_gfx)
  list(APPEND PYSDL3_SATELLITE_DEFS PYSDL3_HAS_GFX=1)
endif()
target_link_libraries(pysdl3 PRIVATE ${PYSDL3_SDL3_TARGET} ${PYSDL3_SATELLITE_LIBS})
if(EMSCRIPTEN)
  # SDL needs this for every keyboard event, and Pyodide's main module does not
  # export it: compile Emscripten's own implementation into the extension.
  target_sources(pysdl3 PRIVATE "${EMSCRIPTEN_ROOT_PATH}/system/lib/html5/dom_pk_codes.c")
endif()
if(APPLE)
  target_link_options(pysdl3 PRIVATE "-undefined" "dynamic_lookup")
elseif(ANDROID AND NOT Python_Development.Module_FOUND)
  # On Android/Bionic, ld.lld defaults to --no-undefined; allow Python C API
  # symbols to resolve from the host interpreter (Termux/Pydroid 3) when no
  # target libpython is linked during NDK cross-compilation.
  target_link_options(pysdl3 PRIVATE "-Wl,--unresolved-symbols=ignore-in-object-files")
endif()
# The native package initializer lives at sdl3/__init__<EXT_SUFFIX>, so there
# is no separately importable C extension module.
set_target_properties(pysdl3 PROPERTIES OUTPUT_NAME "__init__" PREFIX "" SUFFIX "${EXT_SUFFIX}")
# Inject version/platform detection into the C code.
target_compile_definitions(pysdl3 PRIVATE
  PYSDL3_PY_VERSION=${PYSDL3_PY_VERSION}
  ${PYSDL3_OS_DEFINE}=1
  ${PYSDL3_SATELLITE_DEFS})
# The extension sources use C99/C11 features (designated initializers,
# compound literals); MSVC needs the standard to be selected explicitly.
set_target_properties(pysdl3 PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
)
# Install the compiled extension (and optional shared SDL3 libraries) directly
# into the sdl3 package directory for scikit-build-core wheels.
install(TARGETS pysdl3 ${PYSDL3_SHARED_INSTALL_TARGETS} LIBRARY DESTINATION sdl3 RUNTIME DESTINATION sdl3)

# Standalone CMake / custom callers can point CMAKE_LIBRARY_OUTPUT_DIRECTORY at
# a build temp dir. On Windows a MODULE target is a DLL (runtime output), and
# multi-config generators append a configuration subdirectory to
# CMAKE_*_OUTPUT_DIRECTORY unless the per-config property is set, so pin every
# output path to the requested directory explicitly.
if(_pysdl3_inplace AND NOT CMAKE_LIBRARY_OUTPUT_DIRECTORY)
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/src/sdl3")
endif()
if(CMAKE_LIBRARY_OUTPUT_DIRECTORY)
  set(_pysdl3_out "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}")
  set_target_properties(pysdl3 PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${_pysdl3_out}"
    RUNTIME_OUTPUT_DIRECTORY "${_pysdl3_out}"
  )
  foreach(_cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(pysdl3 PROPERTIES
      "LIBRARY_OUTPUT_DIRECTORY_${_cfg}" "${_pysdl3_out}"
      "RUNTIME_OUTPUT_DIRECTORY_${_cfg}" "${_pysdl3_out}"
    )
  endforeach()
endif()
