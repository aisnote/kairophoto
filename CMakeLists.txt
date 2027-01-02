cmake_minimum_required(VERSION 3.20)
project(kairophoto CXX C)
if(WIN32)
  enable_language(RC)
  set(KP_PLATFORM src/platform/win/platform.cpp)
  set(KP_SYSLIBS ws2_32 iphlpapi bcrypt)
  set(KP_DEFS _WIN32_WINNT=0x0A00 UNICODE _UNICODE)
  set(KP_RC src/platform/win/manifest.rc)
else()
  set(KP_PLATFORM src/platform/linux/platform.cpp)
  set(KP_SYSLIBS pthread)
  set(KP_DEFS _GNU_SOURCE)
  set(KP_RC "")
endif()
# Linux without root: headers and libraries unpacked from the distribution's -dev packages (dpkg -x) into one folder
set(KAIROPHOTO_SYSROOT "" CACHE PATH "a folder with usr/include and usr/lib/<triplet> of the -dev packages; empty: the system's")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
option(KAIROPHOTO_NATIVE "tune for this machine (-march=native)" OFF)
# A release: everything linked into the program except libheif (LGPL: kept a DLL, built decoder-only by
# tools/build_libheif.sh, at KAIROPHOTO_HEIF_DIR) and OpenVINO; no MinGW runtime DLLs.
option(KAIROPHOTO_STATIC "link the libraries statically (a release)" OFF)
if(KAIROPHOTO_STATIC AND WIN32)
  # CMake ends a list of static libraries with -Bdynamic: the libraries it adds last (and the C++ runtime the compiler
  # adds after them) would then be DLLs. Back to static first.
  set(CMAKE_CXX_STANDARD_LIBRARIES "-Wl,-Bstatic ${CMAKE_CXX_STANDARD_LIBRARIES}")
endif()
set(KAIROPHOTO_HEIF_DIR "" CACHE PATH "a libheif install to use instead of the system's (include/, lib/libheif.dll.a, bin/libheif.dll)")

# the page, built into the program
set(GEN "${CMAKE_CURRENT_BINARY_DIR}/gen")
file(MAKE_DIRECTORY "${GEN}")
add_custom_command(
  OUTPUT "${GEN}/web_assets.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/index.html -DOUT=${GEN}/web_assets.cpp -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/index.html cmake/embed.cmake)
# the journey film's page (journey.cpp writes it into the film's folder with its data)
add_custom_command(
  OUTPUT "${GEN}/journey_html.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/journey.html -DOUT=${GEN}/journey_html.cpp -DVAR=kJourneyHtml -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/journey.html cmake/embed.cmake)
# the New Year's poster's page (poster.cpp)
add_custom_command(
  OUTPUT "${GEN}/poster_newyear_html.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/poster_newyear.html -DOUT=${GEN}/poster_newyear_html.cpp -DVAR=kPosterNewyearHtml -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/poster_newyear.html cmake/embed.cmake)
add_custom_command(
  OUTPUT "${GEN}/poster_frames_html.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/poster_frames.html -DOUT=${GEN}/poster_frames_html.cpp -DVAR=kPosterFramesHtml -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/poster_frames.html cmake/embed.cmake)
# the languages: Traditional Chinese (made by tools/make_lang.js), Japanese, and what uses them
add_custom_command(
  OUTPUT "${GEN}/ending_js.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/ending.js -DOUT=${GEN}/ending_js.cpp -DVAR=kEndingJs -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/ending.js cmake/embed.cmake)
add_custom_command(
  OUTPUT "${GEN}/bookends_js.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/bookends.js -DOUT=${GEN}/bookends_js.cpp -DVAR=kBookendsJs -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/bookends.js cmake/embed.cmake)
foreach(L lang lang_ja lang_tw)
  string(REPLACE "lang_ja" "LangJa" V "${L}")
  string(REPLACE "lang_tw" "LangTw" V "${V}")
  string(REPLACE "lang" "Lang" V "${V}")
  add_custom_command(
    OUTPUT "${GEN}/${L}_js.cpp"
    COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/${L}.js -DOUT=${GEN}/${L}_js.cpp -DVAR=k${V}Js -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    DEPENDS src/web/${L}.js cmake/embed.cmake)
endforeach()
# the small posters: their templates (for the web page and for KairoFrame) and KairoFrame's page
add_custom_command(
  OUTPUT "${GEN}/card_js.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/card.js -DOUT=${GEN}/card_js.cpp -DVAR=kCardJs -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/card.js cmake/embed.cmake)
add_custom_command(
  OUTPUT "${GEN}/card_html.cpp"
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/src/web/card.html -DOUT=${GEN}/card_html.cpp -DVAR=kCardHtml -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS src/web/card.html cmake/embed.cmake)

# The AI pass (faces, labels, search by description): OpenVINO's C API, from its Windows archive
# (openvino_toolkit_windows_*/runtime). Without it the program is built, and runs, without the AI pass.
set(KAIROPHOTO_OPENVINO_DIR "" CACHE PATH "OpenVINO's runtime folder; empty: no AI pass")
if(KAIROPHOTO_OPENVINO_DIR)
  set(KP_NET src/ai/net_openvino.cpp)
else()
  set(KP_NET src/ai/openvino_none.cpp)
endif()
# NVIDIA graphics (device CUDA): ONNX Runtime's GPU build, a folder with include/ and lib/ (libonnxruntime.so and its
# providers_cuda / providers_shared beside it). Models with an .onnx beside their .xml then run there.
set(KAIROPHOTO_ONNXRUNTIME_DIR "" CACHE PATH "ONNX Runtime (GPU build) with include/ and lib/; empty: no NVIDIA graphics")
if(KAIROPHOTO_ONNXRUNTIME_DIR AND WIN32)
  message(FATAL_ERROR "KAIROPHOTO_ONNXRUNTIME_DIR: wired for Linux only so far")
elseif(KAIROPHOTO_ONNXRUNTIME_DIR)
  list(APPEND KP_NET src/ai/net_onnxruntime.cpp)
else()
  list(APPEND KP_NET src/ai/onnxruntime_none.cpp)
endif()
list(APPEND KP_NET src/ai/net.cpp)

add_library(kpcore STATIC
  src/core/library.cpp src/core/groups.cpp src/core/cleanup.cpp src/core/errors.cpp src/core/events.cpp src/core/places.cpp src/core/faces.cpp src/core/image.cpp src/core/features.cpp src/core/analyze.cpp src/core/scan.cpp
  src/core/ai_pass.cpp src/ai/vision.cpp ${KP_NET}
  ${KP_PLATFORM} third_party/TinyEXIF.cpp)
target_include_directories(kpcore PUBLIC src third_party)
set_source_files_properties(third_party/TinyEXIF.cpp PROPERTIES COMPILE_OPTIONS "-w")   # not ours: its warnings are not ours to fix
target_compile_definitions(kpcore PUBLIC TINYEXIF_NO_XMP_SUPPORT ${KP_DEFS})
if(KAIROPHOTO_SYSROOT)
  file(GLOB KP_SR_INC LIST_DIRECTORIES true "${KAIROPHOTO_SYSROOT}/usr/include/*-linux-gnu")
  file(GLOB KP_SR_LIB LIST_DIRECTORIES true "${KAIROPHOTO_SYSROOT}/usr/lib/*-linux-gnu")
  target_include_directories(kpcore SYSTEM BEFORE PUBLIC "${KAIROPHOTO_SYSROOT}/usr/include" ${KP_SR_INC})
  target_link_directories(kpcore PUBLIC ${KP_SR_LIB})
endif()
target_compile_options(kpcore PRIVATE -Wall -Wextra -Wno-unused-parameter)
if(KAIROPHOTO_NATIVE)
  target_compile_options(kpcore PRIVATE -march=native)
endif()
if(KAIROPHOTO_HEIF_DIR AND NOT WIN32)
  target_include_directories(kpcore BEFORE PUBLIC "${KAIROPHOTO_HEIF_DIR}/include")
  set(KP_HEIF "${KAIROPHOTO_HEIF_DIR}/lib/libheif.so")
elseif(KAIROPHOTO_HEIF_DIR)
  target_include_directories(kpcore BEFORE PUBLIC "${KAIROPHOTO_HEIF_DIR}/include")
  set(KP_HEIF "${KAIROPHOTO_HEIF_DIR}/lib/libheif.dll.a")
  file(COPY "${KAIROPHOTO_HEIF_DIR}/bin/libheif.dll" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
else()
  set(KP_HEIF heif)
endif()
if(KAIROPHOTO_STATIC)
  # webp needs sharpyuv; png needs zlib
  target_link_libraries(kpcore PUBLIC libsqlite3.a libturbojpeg.a libpng16.a libwebp.a libsharpyuv.a libz.a ${KP_HEIF} ${KP_SYSLIBS})
  if(NOT WIN32)
    target_link_libraries(kpcore PUBLIC dl m)              # what the static SQLite needs from the system
  endif()
else()
  target_link_libraries(kpcore PUBLIC sqlite3 turbojpeg png webp ${KP_HEIF} ${KP_SYSLIBS})
endif()
if(KAIROPHOTO_OPENVINO_DIR AND NOT WIN32)
  # Linux: the runtime folder's lib/intel64 (libopenvino_c.so, the plugins, tbb), found at run time through the rpath
  target_include_directories(kpcore PUBLIC "${KAIROPHOTO_OPENVINO_DIR}/include")
  target_link_libraries(kpcore PUBLIC "${KAIROPHOTO_OPENVINO_DIR}/lib/intel64/libopenvino_c.so")
  set(KP_RPATH "${KAIROPHOTO_OPENVINO_DIR}/lib/intel64")
elseif(KAIROPHOTO_OPENVINO_DIR)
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

if(KAIROPHOTO_ONNXRUNTIME_DIR)
  target_include_directories(kpcore PUBLIC "${KAIROPHOTO_ONNXRUNTIME_DIR}/include")
  target_link_libraries(kpcore PUBLIC "${KAIROPHOTO_ONNXRUNTIME_DIR}/lib/libonnxruntime.so")
  list(APPEND KP_RPATH "${KAIROPHOTO_ONNXRUNTIME_DIR}/lib")
endif()
if(KAIROPHOTO_STATIC AND NOT WIN32)
  # a release: the shared libraries (libheif, OpenVINO, ONNX Runtime) in lib/ beside the program
  set(CMAKE_BUILD_RPATH "\$ORIGIN/lib")
elseif(KP_RPATH)
  set(CMAKE_BUILD_RPATH ${KP_RPATH})
endif()

add_executable(kairophoto src/cli/main.cpp src/web/server.cpp src/core/journey.cpp src/core/films.cpp src/core/endings.cpp src/core/bookends.cpp "${GEN}/ending_js.cpp" "${GEN}/bookends_js.cpp" src/core/poster.cpp src/core/wishes.cpp src/core/everyday.cpp src/core/lines_ja.cpp src/core/lang.cpp "${GEN}/lang_js.cpp" "${GEN}/lang_ja_js.cpp" "${GEN}/lang_tw_js.cpp" "${GEN}/card_js.cpp" "${GEN}/card_html.cpp" "${GEN}/web_assets.cpp" "${GEN}/journey_html.cpp" "${GEN}/poster_newyear_html.cpp" "${GEN}/poster_frames_html.cpp" ${KP_RC})
target_link_libraries(kairophoto PRIVATE kpcore)
target_compile_options(kairophoto PRIVATE -Wall -Wextra -Wno-unused-parameter)
if(WIN32)
  target_link_options(kairophoto PRIVATE -static-libgcc -static-libstdc++)
endif()
# Linux: the system's libstdc++, the one OpenVINO and ONNX Runtime use too (two copies of it in one process crash in
# std::call_once across them)
if(KAIROPHOTO_STATIC AND WIN32)
  target_link_options(kairophoto PRIVATE -static)
endif()

add_executable(kp_tests tests/tests.cpp)
target_link_libraries(kp_tests PRIVATE kpcore)
if(KAIROPHOTO_STATIC AND WIN32)
  target_link_options(kp_tests PRIVATE -static)
endif()
