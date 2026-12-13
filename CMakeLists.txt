cmake_minimum_required(VERSION 3.21)
project(hype LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Like Qt's own modules, Hype never throws or catches. Without unwinding tables
# and with link-time optimization, the installed binary is about a quarter smaller.
add_compile_options(-fno-exceptions)
add_compile_definitions(QT_NO_EXCEPTIONS)

# A Qt from Qt's installer unpacked under build/qt/ wins over an older system
# Qt, newest first, unless CMAKE_PREFIX_PATH picks another.
if(NOT CMAKE_PREFIX_PATH AND NOT DEFINED ENV{CMAKE_PREFIX_PATH})
  file(GLOB bundled_qt LIST_DIRECTORIES true ${CMAKE_SOURCE_DIR}/build/qt/*/gcc_64)
  list(SORT bundled_qt COMPARE NATURAL ORDER DESCENDING)
  set(CMAKE_PREFIX_PATH ${bundled_qt})
endif()

find_package(Qt6 6.9 REQUIRED COMPONENTS
  Core Gui Qml Quick QuickControls2 Multimedia Concurrent DBus Svg Widgets Test)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WEBP REQUIRED IMPORTED_TARGET libwebp libwebpdemux)
find_package(ZLIB REQUIRED)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB hype_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
if(NOT APPLE)
  list(FILTER hype_sources EXCLUDE REGEX "/vim[^/]*\\.(cpp|h)$")
endif()
list(REMOVE_ITEM hype_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(hype_core STATIC ${hype_sources})
target_include_directories(hype_core PUBLIC src)
target_link_libraries(hype_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia Qt6::Concurrent
  Qt6::DBus Qt6::Svg PkgConfig::WEBP ZLIB::ZLIB)
target_compile_options(hype_core PUBLIC -Wall -Wextra)
set_target_properties(hype_core PROPERTIES INTERPROCEDURAL_OPTIMIZATION ON)

# The version comes from the release, never from the code: a tag's tarball unpacks as hype-<version>, and a checkout asks git.
get_filename_component(source_dir_name "${CMAKE_CURRENT_SOURCE_DIR}" NAME)
if(source_dir_name MATCHES "^hype-([0-9][0-9.]*)$")
  set(HYPE_VERSION "${CMAKE_MATCH_1}")
else()
  execute_process(COMMAND git describe --tags --always --dirty
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE HYPE_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  string(REGEX REPLACE "^v" "" HYPE_VERSION "${HYPE_VERSION}")
  if(NOT HYPE_VERSION)
    set(HYPE_VERSION dev)
  endif()
endif()

add_executable(hype src/main.cpp src/resources.qrc)
if(APPLE)
  enable_language(OBJCXX)
  target_sources(hype PRIVATE src/titlebar.mm)
  target_link_libraries(hype PRIVATE "-framework AppKit")
  target_link_libraries(hype_core PUBLIC Qt6::Widgets)
  target_sources(hype PRIVATE pkgbuild/Hype.icns)
  set_source_files_properties(pkgbuild/Hype.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(hype PROPERTIES MACOSX_BUNDLE TRUE OUTPUT_NAME Hype
    MACOSX_BUNDLE_GUI_IDENTIFIER com.github.leo-dias.hype
    MACOSX_BUNDLE_BUNDLE_NAME Hype MACOSX_BUNDLE_ICON_FILE Hype.icns
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${HYPE_VERSION}")
  add_custom_command(TARGET hype POST_BUILD COMMAND ${CMAKE_COMMAND} -E create_symlink
    Hype.app/Contents/MacOS/Hype "${CMAKE_BINARY_DIR}/hype"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/pkgbuild/themes"
      "$<TARGET_BUNDLE_DIR:hype>/Contents/Resources/themes")
endif()
target_link_libraries(hype PRIVATE hype_core)
target_compile_definitions(hype PRIVATE HYPE_VERSION="${HYPE_VERSION}")
set_target_properties(hype PROPERTIES INTERPROCEDURAL_OPTIMIZATION ON)

enable_testing()
if(APPLE)
  pkg_check_modules(MSGPACK REQUIRED IMPORTED_TARGET msgpack-c)
  target_link_libraries(hype_core PUBLIC PkgConfig::MSGPACK)
  qt_add_resources(hype_core vim_resources PREFIX "/" BASE src FILES src/hype-nvim.lua)
  add_executable(hype_vim tests/vimtests.cpp src/resources.qrc)
  target_link_libraries(hype_vim PRIVATE hype_core Qt6::Test)
  add_test(NAME hype_vim COMMAND hype_vim)
  set_tests_properties(hype_vim PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endif()

# The tests read exports back with Qt Pdf, which ships in qt6-webengine, so
# building the app alone doesn't need it; testing without it fails, not skips.
find_package(Qt6 6.9 COMPONENTS Pdf)
if(TARGET Qt6::Pdf)
  # The window-level tests load the same QML as the app, so they embed it too.
  add_executable(hype_tests tests/tests.cpp src/resources.qrc)
  target_link_libraries(hype_tests PRIVATE hype_core Qt6::Widgets Qt6::Pdf Qt6::Test)
  set_target_properties(hype_tests PROPERTIES INTERPROCEDURAL_OPTIMIZATION ON)
  add_test(NAME hype_tests COMMAND hype_tests)
  if(APPLE)
    add_test(NAME mac_video COMMAND hype_tests videoHoldsLastFrameAndReplays)
    set_tests_properties(mac_video PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=cocoa")
  endif()
else()
  message(WARNING "Qt Pdf was not found, so the tests can't be built; install qt6-webengine.")
  add_test(NAME hype_tests COMMAND sh -c "echo 'hype_tests needs Qt Pdf, from qt6-webengine' >&2; exit 1")
endif()
# Hype draws its own controls, so the tests keep Qt's platform theme and style out of it.
set_tests_properties(hype_tests PROPERTIES ENVIRONMENT
  "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=generic;QT_STYLE_OVERRIDE=Fusion")

# The commands, exports and shutdown, driven through build/hype as an agent would.
# test_trials covers the trial import tools, which need their own Python packages.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  if(APPLE)
    add_test(NAME mac_bundle COMMAND ${Python3_EXECUTABLE} -m unittest test_macos
      WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/tests)
  endif()
  add_test(NAME hype_commands
    COMMAND ${Python3_EXECUTABLE} -m unittest test_cli test_export test_shutdown
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/tests)
else()
  add_test(NAME hype_commands COMMAND sh -c "echo 'hype_commands needs Python 3' >&2; exit 1")
endif()
set_tests_properties(hype_commands PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
