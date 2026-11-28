cmake_minimum_required(VERSION 3.24)
project(Trace VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Quick QuickControls2 Network WebSockets Sql)
qt_standard_project_setup(REQUIRES 6.8)

add_library(trace_core STATIC
    src/request.cpp src/request.h src/curl.cpp
    src/httpclient.cpp src/httpclient.h
    src/socketclient.cpp src/socketclient.h
    src/store.cpp src/store.h
)
target_include_directories(trace_core PUBLIC src)
target_link_libraries(trace_core PUBLIC Qt6::Core Qt6::Network Qt6::WebSockets Qt6::Sql)

qt_add_executable(Trace WIN32
    src/main.cpp src/controller.cpp src/controller.h
)
set(trace_qml_files
    qml/Main.qml qml/ThemeTokens.qml qml/Sidebar.qml qml/RequestPane.qml
    qml/ResponsePane.qml qml/SocketPane.qml
    qml/ActionButton.qml qml/AnimatedStack.qml qml/EditorArea.qml qml/LineEdit.qml
    qml/SegmentStrip.qml qml/TraceCombo.qml qml/TraceDialog.qml qml/TraceGlyph.qml
)
foreach(file IN LISTS trace_qml_files)
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
qt_add_qml_module(Trace
    URI TraceApp
    SOURCES src/highlighter.cpp src/highlighter.h
    QML_FILES ${trace_qml_files}
)
target_link_libraries(Trace PRIVATE trace_core Qt6::Gui Qt6::Quick Qt6::QuickControls2)

include(GNUInstallDirs)
install(TARGETS Trace RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES README.md DEPENDENCIES.md DESTINATION .)
install(DIRECTORY notices DESTINATION .)
qt_generate_deploy_qml_app_script(TARGET Trace OUTPUT_SCRIPT deploy_trace)
install(SCRIPT ${deploy_trace})

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    qt_add_executable(trace_tests tests/trace_tests.cpp)
    target_link_libraries(trace_tests PRIVATE trace_core Qt6::Test)
    add_test(NAME TraceTests COMMAND trace_tests)
endif()
