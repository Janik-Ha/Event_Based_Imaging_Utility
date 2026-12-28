include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.7.1
)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)

add_executable(ebi_tests
    test_csv.cpp
    test_render.cpp
    test_png.cpp
    test_frames.cpp
    test_source.cpp
    test_video.cpp
    test_dat.cpp
    test_evt2.cpp
    test_evt3.cpp
    test_open.cpp
    test_simulator.cpp
    test_video_reader.cpp
)
target_link_libraries(ebi_tests PRIVATE ebi::ebi Catch2::Catch2WithMain)

include(Catch)
catch_discover_tests(ebi_tests)
