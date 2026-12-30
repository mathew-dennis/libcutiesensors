cmake_minimum_required(VERSION 3.16)
project(cutiesensors VERSION 1.0 LANGUAGES CXX)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(CMAKE_AUTOMOC ON)

include(GNUInstallDirs)

find_package(Qt6 REQUIRED COMPONENTS Core Qml DBus)
find_package(Qt6 COMPONENTS Sensors QUIET)

qt_standard_project_setup()

# ── QML plugin (exact same pattern as libcutiebattery) ───────────────────────
qt_add_qml_module(qmlcutiesensorsplugin
	URI Cutie.Sensors
	VERSION 1.0
	PLUGIN_TARGET qmlcutiesensorsplugin
	OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Cutie/Sensors
	SOURCES
		src/cutiesensors.h
		src/cutiesensors.cpp
)

target_include_directories(qmlcutiesensorsplugin PRIVATE src)
target_link_libraries(qmlcutiesensorsplugin PRIVATE Qt::Core Qt::Qml Qt::DBus)

if(Qt6Sensors_FOUND)
	target_compile_definitions(qmlcutiesensorsplugin PRIVATE HAVE_QTSENSORS)
	target_link_libraries(qmlcutiesensorsplugin PRIVATE Qt::Sensors)
else()
	message(WARNING "Qt6::Sensors not found; falling back to iio-sensor-proxy / Simulation mode.")
endif()

target_compile_definitions(qmlcutiesensorsplugin PRIVATE QT_NO_KEYWORDS)

install(TARGETS qmlcutiesensorsplugin
	DESTINATION "${CMAKE_INSTALL_LIBDIR}/qt6/qml/Cutie/Sensors")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/Cutie/Sensors/qmldir"
	DESTINATION "${CMAKE_INSTALL_LIBDIR}/qt6/qml/Cutie/Sensors")
