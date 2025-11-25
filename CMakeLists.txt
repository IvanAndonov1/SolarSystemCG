cmake_minimum_required(VERSION 3.20)
project(SolarSystemCG)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Executable and sources
add_executable(SolarSystemCG
    main.cpp
    glad.c
    Texture.cpp
    Simulation.cpp
)

# Where to find headers (GLFW, glad, GLM + нашите .h)
target_include_directories(SolarSystemCG PRIVATE
    ${CMAKE_SOURCE_DIR}/external/include
    ${CMAKE_SOURCE_DIR}
)

# For MSVC (Visual Studio toolset)
if (MSVC)
    # Where to find .lib files
    target_link_directories(SolarSystemCG PRIVATE
        ${CMAKE_SOURCE_DIR}/external/lib
    )

    # Link libraries
    target_link_libraries(SolarSystemCG PRIVATE
        glfw3
        opengl32
    )
else()
    message(FATAL_ERROR "This CMake setup is meant for MSVC on Windows.")
endif()
