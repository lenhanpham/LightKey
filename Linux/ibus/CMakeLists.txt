# ibus-engine-lightkey (+ later lightkey-settings). Version = project.yml MARKETING_VERSION, like the other platforms.
find_package(PkgConfig REQUIRED)
pkg_check_modules(IBUS REQUIRED IMPORTED_TARGET ibus-1.0 glib-2.0 gio-2.0 gio-unix-2.0)
pkg_check_modules(X11 IMPORTED_TARGET x11)
include(GNUInstallDirs)

add_executable(ibus-engine-lightkey Engine.cpp Core.cpp Prefs.cpp Crash.cpp)
target_include_directories(ibus-engine-lightkey PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(ibus-engine-lightkey PRIVATE LIGHTKEY_VERSION="${LIGHTKEY_VERSION}" LIGHTKEY_DATADIR="${CMAKE_INSTALL_FULL_DATADIR}/lightkey")
target_compile_options(ibus-engine-lightkey PRIVATE -ffunction-sections -fdata-sections)
target_link_options(ibus-engine-lightkey PRIVATE -Wl,--gc-sections)
target_link_libraries(ibus-engine-lightkey PRIVATE lightkey_engine PkgConfig::IBUS)
if(X11_FOUND)
  target_compile_definitions(ibus-engine-lightkey PRIVATE LIGHTKEY_HAVE_X11)
  target_link_libraries(ibus-engine-lightkey PRIVATE PkgConfig::X11)
endif()
configure_file(lightkey.xml.in ${CMAKE_CURRENT_BINARY_DIR}/lightkey.xml @ONLY)
install(TARGETS ibus-engine-lightkey DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/lightkey.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/ibus/component)
# shared data: the switch sounds (the Mac's .caf files as .wav) and the emoji list of the picker
install(FILES ../sounds/SwitchToVietnamese.wav ../sounds/SwitchToEnglish.wav DESTINATION ${CMAKE_INSTALL_DATADIR}/lightkey/sounds)
install(FILES ${ROOT}/App/Resources/Emoji.json DESTINATION ${CMAKE_INSTALL_DATADIR}/lightkey)

add_subdirectory(../settings ${CMAKE_CURRENT_BINARY_DIR}/settings)
