cmake_minimum_required(VERSION 3.16)

project(OpenRGBSignalRGBQMKPlugin VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(SIGNALRGB_QMK_BUILD_PLUGIN "Build the OpenRGB plugin (needs Qt)" ON)
option(SIGNALRGB_QMK_BUILD_TESTS  "Build the layout parser tests (no Qt needed)" OFF)

#-----------------------------------------------------------#
# OpenRGB headers come from the submodule so the plugin     #
# always matches the plugin API it is built against.        #
#-----------------------------------------------------------#
set(OPENRGB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/OpenRGB)

if(NOT EXISTS ${OPENRGB_DIR}/OpenRGBPluginInterface.h)
    message(FATAL_ERROR "OpenRGB submodule missing, run: git submodule update --init")
endif()

set(OPENRGB_INCLUDE_DIRS
    ${OPENRGB_DIR}
    ${OPENRGB_DIR}/RGBController
    ${OPENRGB_DIR}/dependencies/json
)

if(MSVC)
    add_compile_options(/utf-8)
endif()

#-----------------------------------------------------------#
# hidapi                                                    #
# Windows: OpenRGB's bundled hidapi-hotplug, which          #
# OpenRGB.exe already ships and loads.                      #
# Linux/macOS: system hidapi via pkg-config.                #
#-----------------------------------------------------------#
add_library(signalrgb_qmk_hidapi INTERFACE)

if(WIN32)
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(HIDAPI_ARCH x64)
    else()
        set(HIDAPI_ARCH x86)
    endif()

    set(HIDAPI_DIR ${OPENRGB_DIR}/dependencies/hidapi-hotplug-win)

    target_include_directories(signalrgb_qmk_hidapi INTERFACE ${HIDAPI_DIR}/include)
    target_link_libraries(signalrgb_qmk_hidapi INTERFACE ${HIDAPI_DIR}/${HIDAPI_ARCH}/hidapi-hotplug.lib)
    target_compile_definitions(signalrgb_qmk_hidapi INTERFACE NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(APPLE)
    #-------------------------------------------------------#
    # OpenRGB.app doesn't provide hidapi to plugins, so     #
    # link a static hidapi (CI builds one; pass its prefix  #
    # in CMAKE_PREFIX_PATH). Falls back to pkg-config.      #
    #-------------------------------------------------------#
    find_package(hidapi 0.13 CONFIG QUIET)

    if(TARGET hidapi::hidapi)
        target_link_libraries(signalrgb_qmk_hidapi INTERFACE hidapi::hidapi)
    else()
        find_package(PkgConfig REQUIRED)
        pkg_search_module(HIDAPI REQUIRED IMPORTED_TARGET hidapi)
        target_link_libraries(signalrgb_qmk_hidapi INTERFACE PkgConfig::HIDAPI)
    endif()
else()
    find_package(PkgConfig REQUIRED)
    pkg_search_module(HIDAPI REQUIRED IMPORTED_TARGET hidapi-hidraw hidapi-libusb hidapi)
    target_link_libraries(signalrgb_qmk_hidapi INTERFACE PkgConfig::HIDAPI)
endif()

#-----------------------------------------------------------#
# Plugin                                                    #
#-----------------------------------------------------------#
if(SIGNALRGB_QMK_BUILD_PLUGIN)
    set(CMAKE_AUTOMOC ON)

    # OpenRGB can be built with Qt5 or Qt6; the plugin must use the same one.
    find_package(QT NAMES Qt6 Qt5 COMPONENTS Core Gui Widgets REQUIRED)
    find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Core Gui Widgets REQUIRED)

    add_library(AnOpenRGBSignalRGBQMKPlugin MODULE
        src/OpenRGBSignalRGBQMKPlugin.cpp
        src/OpenRGBSignalRGBQMKPlugin.h
        src/SignalRGBQMKDevice.cpp
        src/SignalRGBQMKDevice.h
        src/SignalRGBQMKLayouts.cpp
        src/SignalRGBQMKLayouts.h
        src/SignalRGBQMKLayoutFetcher.cpp
        src/SignalRGBQMKLayoutFetcher.h
        src/SignalRGBQMKKeyNames.cpp
        src/SignalRGBQMKKeyNames.h
        ${OPENRGB_DIR}/RGBController/RGBControllerKeyNames.cpp
        src/SignalRGBQMKLog.h
        src/SignalRGBQMKProtocol.cpp
        src/SignalRGBQMKProtocol.h
        src/OpenRGBSignalRGBQMKPlugin.json
    )

    target_include_directories(AnOpenRGBSignalRGBQMKPlugin PRIVATE src ${OPENRGB_INCLUDE_DIRS})

    target_link_libraries(AnOpenRGBSignalRGBQMKPlugin PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
    )

    target_link_libraries(AnOpenRGBSignalRGBQMKPlugin PRIVATE signalrgb_qmk_hidapi)

    if(WIN32)
        target_link_libraries(AnOpenRGBSignalRGBQMKPlugin PRIVATE winhttp)
    else()
        target_link_libraries(AnOpenRGBSignalRGBQMKPlugin PRIVATE ${CMAKE_DL_LIBS})
    endif()

    set_target_properties(AnOpenRGBSignalRGBQMKPlugin PROPERTIES
        PREFIX ""
        SUFFIX ${CMAKE_SHARED_MODULE_SUFFIX}
    )

    #-------------------------------------------------------#
    # macOS: .dylib, and find Qt in OpenRGB.app's bundled   #
    # frameworks rather than the build machine's Qt         #
    #-------------------------------------------------------#
    if(APPLE)
        set_target_properties(AnOpenRGBSignalRGBQMKPlugin PROPERTIES
            SUFFIX                  ".dylib"
            BUILD_WITH_INSTALL_RPATH ON
            INSTALL_RPATH           "@executable_path/../Frameworks;@loader_path"
        )
    endif()

    #-------------------------------------------------------#
    # Install: OpenRGB's system plugin folder on Linux.     #
    # Flatpak overrides the folder (see flatpak/).          #
    #-------------------------------------------------------#
    set(SIGNALRGB_QMK_PLUGIN_INSTALL_DIR "lib/openrgb/plugins" CACHE STRING "Plugin install folder, relative to the install prefix")

    install(TARGETS AnOpenRGBSignalRGBQMKPlugin
        LIBRARY DESTINATION ${SIGNALRGB_QMK_PLUGIN_INSTALL_DIR}
        RUNTIME DESTINATION ${SIGNALRGB_QMK_PLUGIN_INSTALL_DIR}
    )

    #-------------------------------------------------------#
    # Packages (cpack -G DEB / RPM). Dependencies are found #
    # from the built plugin. OpenRGB itself is not a hard   #
    # dependency: it may come from a .deb, an AppImage or   #
    # a source build.                                       #
    #-------------------------------------------------------#
    set(CPACK_PACKAGE_NAME                  "openrgb-plugin-signalrgb-qmk")
    set(CPACK_PACKAGE_VENDOR                "qiangqiang101")
    set(CPACK_PACKAGE_CONTACT               "qiangqiang101 <https://github.com/qiangqiang101>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY   "OpenRGB plugin for keyboards running SignalRGB QMK firmware")
    set(CPACK_PACKAGE_HOMEPAGE_URL          "https://github.com/qiangqiang101/OpenRGB-SRGB-QMK-Plugin")
    set(CPACK_RESOURCE_FILE_LICENSE         "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(CPACK_PACKAGING_INSTALL_PREFIX      "/usr")
    set(CPACK_STRIP_FILES                   ON)

    set(CPACK_DEBIAN_PACKAGE_SECTION        "misc")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS      ON)
    set(CPACK_DEBIAN_PACKAGE_ENHANCES       "openrgb")
    set(CPACK_DEBIAN_FILE_NAME              DEB-DEFAULT)

    set(CPACK_RPM_PACKAGE_LICENSE           "GPL-2.0-or-later")
    set(CPACK_RPM_PACKAGE_GROUP             "Applications/System")
    set(CPACK_RPM_PACKAGE_AUTOREQ           ON)
    set(CPACK_RPM_FILE_NAME                 RPM-DEFAULT)
    set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION /usr/lib/openrgb /usr/lib/openrgb/plugins)

    #-------------------------------------------------------#
    # CI passes the release tag's version (e.g. 1.0.1)      #
    #-------------------------------------------------------#
    if(SIGNALRGB_QMK_PACKAGE_VERSION)
        set(CPACK_PACKAGE_VERSION ${SIGNALRGB_QMK_PACKAGE_VERSION})
    endif()

    include(CPack)
endif()

#-----------------------------------------------------------#
# Tests                                                     #
#-----------------------------------------------------------#
if(SIGNALRGB_QMK_BUILD_TESTS)
    enable_testing()

    add_executable(SignalRGBQMKLayoutTests
        tests/LayoutTests.cpp
        src/SignalRGBQMKLayouts.cpp
        src/SignalRGBQMKKeyNames.cpp
        ${OPENRGB_DIR}/RGBController/RGBControllerKeyNames.cpp
    )

    target_include_directories(SignalRGBQMKLayoutTests PRIVATE src ${OPENRGB_INCLUDE_DIRS})

    add_test(NAME SignalRGBQMKLayoutTests COMMAND SignalRGBQMKLayoutTests)

    #-------------------------------------------------------#
    # Read-only hardware probe: lists SignalRGB keyboards   #
    #-------------------------------------------------------#
    add_executable(SignalRGBQMKProbe
        tests/ProbeTool.cpp
        src/SignalRGBQMKProtocol.cpp
    )

    target_include_directories(SignalRGBQMKProbe PRIVATE src)
    target_link_libraries(SignalRGBQMKProbe PRIVATE signalrgb_qmk_hidapi)

    if(WIN32)
        add_custom_command(TARGET SignalRGBQMKProbe POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HIDAPI_DIR}/${HIDAPI_ARCH}/hidapi-hotplug.dll $<TARGET_FILE_DIR:SignalRGBQMKProbe>)
    endif()

    #-------------------------------------------------------#
    # Manual tool: downloads layouts for a VID/PID from     #
    # SRGBmods/qmk-plugins (needs network, not a ctest)     #
    #-------------------------------------------------------#
    if(WIN32)
        add_executable(SignalRGBQMKFetchTool
            tests/FetchTool.cpp
            src/SignalRGBQMKLayoutFetcher.cpp
            src/SignalRGBQMKLayouts.cpp
        )

        target_include_directories(SignalRGBQMKFetchTool PRIVATE src ${OPENRGB_INCLUDE_DIRS})
        target_compile_definitions(SignalRGBQMKFetchTool PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
        target_link_libraries(SignalRGBQMKFetchTool PRIVATE winhttp)
    endif()
endif()
