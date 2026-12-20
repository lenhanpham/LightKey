# LightKey.exe: tray app + hooks. Built only on Windows (MSVC).
# One version for every platform: project.yml's MARKETING_VERSION, unless -DLIGHTKEY_VERSION overrides it.
unset(LIGHTKEY_VERSION CACHE)   # never a stale cached value
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../../project.yml")
if(NOT LIGHTKEY_VERSION)
  file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../../project.yml" _mv REGEX "MARKETING_VERSION: \"")
  string(REGEX REPLACE ".*MARKETING_VERSION: \"([^\"]+)\".*" "\\1" LIGHTKEY_VERSION "${_mv}")
endif()
string(REPLACE "." "," LIGHTKEY_VERSION_RC "${LIGHTKEY_VERSION}")
if(NOT LIGHTKEY_BUILD)
  file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../../project.yml" _bv REGEX "CURRENT_PROJECT_VERSION: \"")
  string(REGEX REPLACE ".*CURRENT_PROJECT_VERSION: \"([^\"]+)\".*" "\\1" LIGHTKEY_BUILD "${_bv}")
endif()
message(STATUS "LightKey version ${LIGHTKEY_VERSION} (${LIGHTKEY_BUILD})")
add_executable(lightkey WIN32 main.cpp Core.cpp Prefs.cpp Site.cpp Settings.cpp Emoji.cpp ExcludedApps.cpp Updater.cpp CrashReporter.cpp third_party/tweetnacl.c LightKey.rc)
set_source_files_properties(third_party/tweetnacl.c PROPERTIES COMPILE_FLAGS "/w")
set_target_properties(lightkey PROPERTIES OUTPUT_NAME LightKey)
target_include_directories(lightkey PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(lightkey PRIVATE UNICODE _UNICODE LIGHTKEY_VERSION="${LIGHTKEY_VERSION}" LIGHTKEY_BUILD="${LIGHTKEY_BUILD}" "LIGHTKEY_VERSION_RC=${LIGHTKEY_VERSION_RC},0")
target_link_libraries(lightkey PRIVATE lightkey_engine delayimp user32 shell32 gdi32 advapi32 imm32 psapi ole32 oleaut32 comctl32 gdiplus winhttp winmm d2d1 dwrite dwmapi normaliz version uuid wtsapi32)
target_link_options(lightkey PRIVATE /MANIFEST:NO /OPT:REF /OPT:ICF
  /DELAYLOAD:d2d1.dll /DELAYLOAD:dwrite.dll /DELAYLOAD:gdiplus.dll /DELAYLOAD:dwmapi.dll
  /DELAYLOAD:comctl32.dll /DELAYLOAD:winhttp.dll /DELAYLOAD:winmm.dll
  /DELAYLOAD:version.dll /DELAYLOAD:normaliz.dll /DELAYLOAD:ole32.dll /DELAYLOAD:oleaut32.dll /DELAYLOAD:wtsapi32.dll)
# Live test runner: a window with an edit control, types through SendInput while LightKey runs, reads the text back.
add_executable(lightkey_livetest ../Tests/livetest.cpp Prefs.cpp)
target_include_directories(lightkey_livetest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(lightkey_livetest PRIVATE lightkey_engine user32 advapi32 shell32)
target_compile_definitions(lightkey_livetest PRIVATE UNICODE _UNICODE)
