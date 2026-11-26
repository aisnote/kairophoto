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

# The AI pass (faces, labels, search by description): OpenVINO's C API, from its Windows archive
# (openvino_toolkit_windows_*/runtime). Without it the program is built, and runs, without the AI pass.
set(KAIROPHOTO_OPENVINO_DIR "" CACHE PATH "OpenVINO's runtime folder; empty: no AI pass")
if(KAIROPHOTO_OPENVINO_DIR)
  set(KP_NET src/ai/net_openvino.cpp)
else()
  set(KP_NET src/ai/net_none.cpp)
endif()

add_library(kpcore STATIC
  src/core/library.cpp src/core/groups.cpp src/core/image.cpp src/core/features.cpp src/core/analyze.cpp src/core/scan.cpp
  src/core/ai_pass.cpp src/ai/vision.cpp ${KP_NET}
  src/platform/win/platform.cpp third_party/TinyEXIF.cpp)
target_include_directories(kpcore PUBLIC src third_party)
set_source_files_properties(third_party/TinyEXIF.cpp PROPERTIES COMPILE_OPTIONS "-w")   # not ours: its warnings are not ours to fix
target_compile_definitions(kpcore PUBLIC TINYEXIF_NO_XMP_SUPPORT _WIN32_WINNT=0x0A00 UNICODE _UNICODE)
target_compile_options(kpcore PRIVATE -Wall -Wextra -Wno-unused-parameter)
if(KAIROPHOTO_NATIVE)
  target_compile_options(kpcore PRIVATE -march=native)
endif()
target_link_libraries(kpcore PUBLIC sqlite3 turbojpeg png webp heif ws2_32 iphlpapi bcrypt)
if(KAIROPHOTO_OPENVINO_DIR)
  target_include_directories(kpcore PUBLIC "${KAIROPHOTO_OPENVINO_DIR}/include")
  target_link_libraries(kpcore PUBLIC "${KAIROPHOTO_OPENVINO_DIR}/lib/intel64/Release/openvino_c.lib")
  # what the program loads at run time, beside it in the build folder
  foreach(dll openvino_c openvino openvino_intel_cpu_plugin openvino_intel_gpu_plugin openvino_intel_npu_plugin openvino_auto_plugin openvino_ir_frontend)
    file(COPY "${KAIROPHOTO_OPENVINO_DIR}/bin/intel64/Release/${dll}.dll" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
  endforeach()
  file(GLOB TBB_DLLS "${KAIROPHOTO_OPENVINO_DIR}/3rdparty/tbb/bin/tbb*.dll")
  list(FILTER TBB_DLLS EXCLUDE REGEX "_debug")
  file(COPY ${TBB_DLLS} DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
endif()

add_executable(kairophoto src/cli/main.cpp src/web/server.cpp "${GEN}/web_assets.cpp" src/platform/win/manifest.rc)
target_link_libraries(kairophoto PRIVATE kpcore)
target_compile_options(kairophoto PRIVATE -Wall -Wextra -Wno-unused-parameter)
target_link_options(kairophoto PRIVATE -static-libgcc -static-libstdc++)

add_executable(kp_tests tests/tests.cpp)
target_link_libraries(kp_tests PRIVATE kpcore)
