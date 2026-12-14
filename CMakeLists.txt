cmake_minimum_required(VERSION 3.10)
project(Klonk LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/modules)
set(MACOSX_MAKE_BUNDLE ON)

if(WIN32)
	set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /subsystem:windows /ENTRY:mainCRTStartup")
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY $<1:${CMAKE_BINARY_DIR}/bin>)
elseif(UNIX)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()

set(PHALANXTRAY_EXE_FILES
	source/ContentMode/ContentModeBase.cpp
	source/ContentMode/ContentModeFFXIV.cpp
	source/ContentMode/ContentModePercent.cpp
	source/ContentMode/ContentModeTime.cpp
	source/DisplayText.cpp
	source/NotificationWatcher.cpp
	source/SerialLink.cpp
	source/Transliterate.cpp
	source/savedata.cpp
	source/main.cpp
	lib/loguru/loguru.cpp
)

if(WIN32)
	set(PHALANXTRAY_EXE_FILES ${PHALANXTRAY_EXE_FILES} source/Platform/windows.cpp)
	configure_file(${CMAKE_CURRENT_LIST_DIR}/data/icon.ico ${CMAKE_BINARY_DIR}/bin/icon.ico COPYONLY)
	add_executable(PhalanxTray ${PHALANXTRAY_EXE_FILES} data/appicon.rc)
elseif(APPLE)
	if(APPLE AND ${MACOSX_MAKE_BUNDLE})
		set(PHALANXTRAY_EXE_FILES ${PHALANXTRAY_EXE_FILES} source/Platform/darwin.mm)
		set(MACOSX_BUNDLE_ICON_FILE icon.icns)
		set(MACOSX_BUNDLE_GUI_IDENTIFIER donk.phalanxtray)
		set(APP_ICON_MACOSX 
			${CMAKE_CURRENT_LIST_DIR}/data/icon.icns
			${CMAKE_CURRENT_LIST_DIR}/data/icon.png
		)
		set_source_files_properties(${APP_ICON_MACOSX} PROPERTIES
			MACOSX_PACKAGE_LOCATION "Resources")
		add_executable(PhalanxTray MACOSX_BUNDLE ${PHALANXTRAY_EXE_FILES} ${MACOSX_BUNDLE_INFO_PLIST} ${APP_ICON_MACOSX})
	else()
		configure_file(${CMAKE_CURRENT_LIST_DIR}/data/icon.png ${CMAKE_BINARY_DIR}/bin/icon.png COPYONLY)
		add_executable(PhalanxTray ${PHALANXTRAY_EXE_FILES})
	endif()
elseif(UNIX)
	set(PHALANXTRAY_EXE_FILES ${PHALANXTRAY_EXE_FILES} source/Platform/linux.cpp)
	configure_file(${CMAKE_CURRENT_LIST_DIR}/data/icon.png ${CMAKE_BINARY_DIR}/bin/icon.png COPYONLY)
	add_executable(PhalanxTray ${PHALANXTRAY_EXE_FILES})
endif()

target_include_directories(PhalanxTray PRIVATE include)

add_subdirectory(lib/tray EXCLUDE_FROM_ALL)
add_subdirectory(lib/serial EXCLUDE_FROM_ALL)
add_subdirectory(lib/fmt EXCLUDE_FROM_ALL)
add_subdirectory(lib/asio EXCLUDE_FROM_ALL)

target_include_directories(PhalanxTray PUBLIC lib/tray)
target_link_libraries(PhalanxTray PUBLIC tray::tray)

target_include_directories(PhalanxTray PUBLIC lib/serial/include)
target_link_libraries(PhalanxTray PUBLIC serial)

target_include_directories(PhalanxTray PUBLIC lib/fmt/include)
target_link_libraries(PhalanxTray PUBLIC fmt)

target_link_libraries(PhalanxTray PUBLIC asio::asio)

target_include_directories(PhalanxTray PUBLIC lib/loguru)

# Desktop notifications are read from the session bus, which needs libdbus.
# Without it the app builds, but the notification feature stays off.
if(UNIX AND NOT APPLE)
	find_package(PkgConfig QUIET)
	if(PkgConfig_FOUND)
		pkg_check_modules(DBUS QUIET dbus-1)
	endif()

	if(DBUS_FOUND)
		target_include_directories(PhalanxTray PRIVATE ${DBUS_INCLUDE_DIRS})
		target_link_libraries(PhalanxTray PRIVATE ${DBUS_LIBRARIES})
		target_compile_definitions(PhalanxTray PRIVATE PHALANXTRAY_HAVE_DBUS)
	else()
		message(WARNING "dbus-1 not found; PhalanxTray will not show desktop notifications")
	endif()
endif()

if(MSVC)
	target_compile_options(PhalanxTray PRIVATE /W4)
else()
	# TrayMenu/TrayIcon have default member initializers, so partial aggregate
	# initialization is intended; -Wextra's field-initializer warning is noise.
	target_compile_options(PhalanxTray PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
endif()

# --- Installation ---------------------------------------------------------
include(GNUInstallDirs)

set(PHALANXTRAY_APP_ID io.github.ddebruijne.PhalanxTray)

install(TARGETS PhalanxTray
	RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
	BUNDLE DESTINATION .)

if(UNIX AND NOT APPLE)
	install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/data/icon-256.png
		DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps
		RENAME ${PHALANXTRAY_APP_ID}.png)
	install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/data/${PHALANXTRAY_APP_ID}.desktop
		DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
	install(FILES ${CMAKE_CURRENT_SOURCE_DIR}/data/${PHALANXTRAY_APP_ID}.metainfo.xml
		DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)

	# Absolute path to the installed icon, used when not running under Flatpak.
	target_compile_definitions(PhalanxTray PRIVATE
		PHALANXTRAY_ICON_PATH="${CMAKE_INSTALL_FULL_DATADIR}/icons/hicolor/256x256/apps/${PHALANXTRAY_APP_ID}.png")
endif()
