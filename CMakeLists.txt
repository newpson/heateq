cmake_minimum_required(VERSION 3.14)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(heateq LANGUAGES CXX)

find_package(glm REQUIRED)
find_package(glfw3 REQUIRED)
find_package(OpenGL REQUIRED)
find_package(GLEW REQUIRED)

set(IMGUI_BUILD_GLFW_BINDING TRUE)
set(IMGUI_BUILD_OPENGL3_BINDING TRUE)
add_library(imgui)
target_sources(imgui
    PRIVATE
    imgui/imgui.cpp
    imgui/imgui_demo.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_tables.cpp
    imgui/imgui_widgets.cpp
    imgui/backends/imgui_impl_glfw.cpp
    imgui/backends/imgui_impl_opengl3.cpp
    PUBLIC
    imgui/imgui.h
    imgui/backends/imgui_impl_glfw.h
    imgui/backends/imgui_impl_opengl3.h)
target_link_libraries(imgui
    PRIVATE
    glfw
    OpenGL::GL)
target_include_directories(imgui
    PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/imgui)

add_library(implot3d)
target_sources(implot3d
    PRIVATE
    implot3d/implot3d.cpp
    implot3d/implot3d_items.cpp
    implot3d/implot3d_meshes.cpp
    implot3d/implot3d_demo.cpp
    PUBLIC
    implot3d/implot3d.h)
target_link_libraries(implot3d
    PRIVATE
    imgui)
target_include_directories(implot3d
    PUBLIC
    ${CMAKE_CURRENT_LIST_DIR}/implot3d)

# add_compile_options(-g -fsanitize=address)
# add_link_options(-fsanitize=address)

add_executable(heateq-gui)
target_sources(heateq-gui
    PRIVATE
    main.cpp)
target_link_libraries(heateq-gui
    PRIVATE
    GLEW::GLEW
    OpenGL::GL
    glfw
    imgui
    implot3d)
