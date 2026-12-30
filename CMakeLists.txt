cmake_minimum_required(VERSION 3.16)
project(pysdl3 C)

# For clang-tidy / IDE tooling: emits compile_commands.json in the build dir.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT PYTHON_EXECUTABLE)
  set(PYTHON_EXECUTABLE python3)
endif()
if(NOT PYTHON_INCLUDE_DIR)
  execute_process(
    COMMAND "${PYTHON_EXECUTABLE}" -c "import sysconfig; print(sysconfig.get_path('include'))"
    OUTPUT_VARIABLE PYTHON_INCLUDE_DIR
    OUTPUT_STRIP_TRAILING_WHITESPACE
  )
endif()
if(NOT EXT_SUFFIX)
  set(EXT_SUFFIX ".so")
endif()

execute_process(
  COMMAND "${PYTHON_EXECUTABLE}" -c "import sys; print('%d.%d.%d' % sys.version_info[:3])"
  OUTPUT_VARIABLE PYTHON_VERSION
  OUTPUT_STRIP_TRAILING_WHITESPACE
  RESULT_VARIABLE PYTHON_VERSION_RESULT
)
if(NOT PYTHON_VERSION_RESULT EQUAL 0)
  message(FATAL_ERROR "Could not determine the running Python version")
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
elseif(UNIX)
  set(PYSDL3_OS_DEFINE PYSDL3_OS_UNIX)
endif()

if(EXISTS "${PYTHON_INCLUDE_DIR}/Python.h")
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

include(FetchContent)
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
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

file(GLOB SDL3_NATIVE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/native/*.c")
add_library(_sdl3 MODULE ${SDL3_NATIVE_SOURCES})
target_include_directories(_sdl3 PRIVATE "${PYTHON_HEADER_DIR}")
target_link_libraries(_sdl3 PRIVATE SDL3::SDL3-static)
set_target_properties(_sdl3 PROPERTIES PREFIX "" SUFFIX "${EXT_SUFFIX}")
# Inject version/platform detection into the C code.
target_compile_definitions(_sdl3 PRIVATE
  PYSDL3_PY_VERSION=${PYSDL3_PY_VERSION}
  ${PYSDL3_OS_DEFINE}=1)
# The extension sources use C99/C11 features (designated initializers,
# compound literals); MSVC needs the standard to be selected explicitly.
set_target_properties(_sdl3 PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
)
# setup.py points CMAKE_LIBRARY_OUTPUT_DIRECTORY at its build temp and copies
# the built module from there. On Windows a MODULE target is a DLL (runtime
# output), and multi-config generators append a configuration subdirectory to
# CMAKE_*_OUTPUT_DIRECTORY unless the per-config property is set, so pin every
# output path to the requested directory explicitly.
if(CMAKE_LIBRARY_OUTPUT_DIRECTORY)
  set(_pysdl3_out "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}")
  set_target_properties(_sdl3 PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${_pysdl3_out}"
    RUNTIME_OUTPUT_DIRECTORY "${_pysdl3_out}"
  )
  foreach(_cfg IN ITEMS DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(_sdl3 PROPERTIES
      "LIBRARY_OUTPUT_DIRECTORY_${_cfg}" "${_pysdl3_out}"
      "RUNTIME_OUTPUT_DIRECTORY_${_cfg}" "${_pysdl3_out}"
    )
  endforeach()
endif()
