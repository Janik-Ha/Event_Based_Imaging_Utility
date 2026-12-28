cmake_minimum_required(VERSION 3.21)
project(Event_Based_Imaging_Utility VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_EXTENSIONS OFF)   # -std=c++20, not gnu++20

add_library(ebi STATIC
    src/io/csv.cpp
    src/io/png.cpp
    src/io/dat.cpp
    src/io/evt2.cpp
    src/io/evt3.cpp
    src/io/open.cpp
    src/render/renderer.cpp
    src/render/frame_builder.cpp
    src/sim/event_simulator.cpp
    src/video/process_pipe.cpp
    src/video/video_writer.cpp
    src/video/video_reader.cpp
)
add_library(ebi::ebi ALIAS ebi)
target_include_directories(ebi PUBLIC include)
target_compile_features(ebi PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(ebi PRIVATE /W4)
else()
    target_compile_options(ebi PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(ebi_smoke examples/smoke.cpp)
target_link_libraries(ebi_smoke PRIVATE ebi::ebi)

add_executable(ebi_render_csv examples/render_csv.cpp)
target_link_libraries(ebi_render_csv PRIVATE ebi::ebi)

add_executable(ebi_render_frames examples/render_frames.cpp)
target_link_libraries(ebi_render_frames PRIVATE ebi::ebi)

add_executable(ebi_render_video examples/render_video.cpp)
target_link_libraries(ebi_render_video PRIVATE ebi::ebi)

add_executable(ebi_video_to_events examples/video_to_events.cpp)
target_link_libraries(ebi_video_to_events PRIVATE ebi::ebi)

add_executable(ebi_convert examples/convert.cpp)
target_link_libraries(ebi_convert PRIVATE ebi::ebi)

add_executable(ebi_live examples/live.cpp)
target_link_libraries(ebi_live PRIVATE ebi::ebi)

option(EBI_BUILD_TESTS "Build the unit tests" ON)
if(EBI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
