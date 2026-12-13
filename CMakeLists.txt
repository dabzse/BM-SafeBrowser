cmake_minimum_required(VERSION 3.21)
project(BM_SafeBrowser VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

option(BM_ENABLE_RUST_SHIELD "Build and link Rust bm_shield_core C-ABI crate" OFF)

find_package(Qt6 REQUIRED COMPONENTS Widgets WebEngineWidgets)

# Workaround for modern macOS / Xcode 26 SDK removing AGL.framework (QTBUG-137687)
if(APPLE)
    foreach(_qt_ogl_target IN ITEMS WrapOpenGL::WrapOpenGL Qt6::Gui)
        if(TARGET "${_qt_ogl_target}")
            get_target_property(_ogl_libs "${_qt_ogl_target}" INTERFACE_LINK_LIBRARIES)
            if(_ogl_libs)
                list(FILTER _ogl_libs EXCLUDE REGEX "AGL")
                set_target_properties("${_qt_ogl_target}" PROPERTIES INTERFACE_LINK_LIBRARIES "${_ogl_libs}")
            endif()
        endif()
    endforeach()
endif()

set(SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/ProfileManager.cpp
    src/AppSidebar.cpp
    src/AppConfigStore.cpp
    src/AppSettings.cpp
    src/PortablePaths.cpp
    src/ShieldInterceptor.cpp
    src/SidePanelWidget.cpp
    src/PasswordManagerDialog.cpp
    src/ExtensionsDialog.cpp
    src/I18n.cpp
    src/BookmarkStore.cpp
    src/CommandPaletteDialog.cpp
    src/TabSearchPopup.cpp
    src/SidebarPreviewPopup.cpp
    src/WebExtensionBridge.cpp
    src/Theme.cpp
    src/RightQuickDock.cpp
)

set(HEADERS
    src/MainWindow.h
    src/ProfileManager.h
    src/AppSidebar.h
    src/AppConfigStore.h
    src/AppSettings.h
    src/PortablePaths.h
    src/ShieldInterceptor.h
    src/SidePanelWidget.h
    src/PasswordManagerDialog.h
    src/ExtensionsDialog.h
    src/I18n.h
    src/BookmarkStore.h
    src/CommandPaletteDialog.h
    src/TabSearchPopup.h
    src/SidebarPreviewPopup.h
    src/WebExtensionBridge.h
    src/Theme.h
    src/RightQuickDock.h
)

qt_add_executable(bmsb
    ${SOURCES}
    ${HEADERS}
)

target_link_libraries(bmsb PRIVATE
    Qt6::Widgets
    Qt6::WebEngineWidgets
)

target_include_directories(bmsb PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(bmsb PRIVATE
    BM_APP_VERSION="${PROJECT_VERSION}"
)

if(WIN32)
    set_target_properties(bmsb PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

if(MSVC)
    target_compile_options(bmsb PRIVATE /utf-8)
endif()

if(BM_ENABLE_RUST_SHIELD)
    find_program(CARGO_EXECUTABLE cargo REQUIRED)
    set(RUST_CRATE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/rust/bm_shield_core")
    set(RUST_LIB "${RUST_CRATE_DIR}/target/release/libbm_shield_core.a")
    add_custom_command(
        OUTPUT "${RUST_LIB}"
        COMMAND "${CARGO_EXECUTABLE}" build --release
        WORKING_DIRECTORY "${RUST_CRATE_DIR}"
        COMMENT "Building Rust bm_shield_core static library"
    )
    add_custom_target(bm_shield_core_rust DEPENDS "${RUST_LIB}")
    add_dependencies(bmsb bm_shield_core_rust)
    target_include_directories(bmsb PRIVATE "${RUST_CRATE_DIR}/include")
    target_link_libraries(bmsb PRIVATE "${RUST_LIB}" dl pthread)
    target_compile_definitions(bmsb PRIVATE BM_HAS_RUST_SHIELD=1)
endif()

# Portable layout: create runtime directories beside the bmsb binary
add_custom_command(TARGET bmsb POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/data"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/data/containers"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/data/favicons"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/data/avatars"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/data/lists"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/fonts"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/icons"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/wallpapers"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/extensions"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/plugins"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/captures"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/downloads"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:bmsb>/docs"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/app_icon.svg" "$<TARGET_FILE_DIR:bmsb>/icons/app_icon.svg"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/ws_default.svg" "$<TARGET_FILE_DIR:bmsb>/icons/ws_default.svg"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/ws_work.svg" "$<TARGET_FILE_DIR:bmsb>/icons/ws_work.svg"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/ws_research.svg" "$<TARGET_FILE_DIR:bmsb>/icons/ws_research.svg"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/ws_social.svg" "$<TARGET_FILE_DIR:bmsb>/icons/ws_social.svg"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/ws_entertainment.svg" "$<TARGET_FILE_DIR:bmsb>/icons/ws_entertainment.svg"
    COMMENT "Creating portable runtime directories and copying icons beside bmsb"
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/docs/index.html")
    add_custom_command(TARGET bmsb POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/docs/index.html" "$<TARGET_FILE_DIR:bmsb>/docs/index.html"
    )
endif()
