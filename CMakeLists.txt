cmake_minimum_required(VERSION 3.20)
project(kairophoto CXX C RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
option(KAIROPHOTO_NATIVE "tune for this machine (-march=native)" OFF)

# the page, built into the program
set(GEN "${CMAKE_CURRENT_BINARY_DIR}/gen")
file(MAKE_DIRECTORY "${GEN}")
add_custom_command(
  OUTPUT "${GEN}/web_assets.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/index.html -DOUT=${GEN}/web_assets.cpp -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/index.html cmake/embed.cmake)

add_library(kpcore STATIC
  src/core/library.cpp src/core/groups.cpp src/core/image.cpp src/core/features.cpp src/core/analyze.cpp src/core/scan.cpp
  src/platform/win/platform.cpp third_party/TinyEXIF.cpp)
target_include_directories(kpcore PUBLIC src third_party)
target_compile_definitions(kpcore PUBLIC TINYEXIF_NO_XMP_SUPPORT _WIN32_WINNT=0x0A00 UNICODE _UNICODE)
target_compile_options(kpcore PRIVATE -Wall -Wextra -Wno-unused-parameter)
if(KAIROPHOTO_NATIVE)
  target_compile_options(kpcore PRIVATE -march=native)
endif()
target_link_libraries(kpcore PUBLIC sqlite3 turbojpeg png webp heif ws2_32 iphlpapi bcrypt)

add_executable(kairophoto src/cli/main.cpp src/web/server.cpp "${GEN}/web_assets.cpp" src/platform/win/manifest.rc)
target_link_libraries(kairophoto PRIVATE kpcore)
target_compile_options(kairophoto PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_options(kairophoto PRIVATE -static-libgcc -static-libstdc++)

add_executable(kp_tests tests/tests.cpp)
target_link_libraries(kp_tests PRIVATE kpcore)
