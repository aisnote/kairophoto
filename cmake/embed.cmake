# embed.cmake — writes the page (IN) as a C++ string (OUT): kp::kIndexHtml
file(READ "${IN}" CONTENT)
string(FIND "${CONTENT}" ")KPHTML\"" BAD)
if(NOT BAD EQUAL -1)
  message(FATAL_ERROR "${IN} holds the raw string's end marker")
endif()
file(WRITE "${OUT}" "// generated from src/web/index.html by cmake/embed.cmake\nnamespace kp { extern const char* kIndexHtml; const char* kIndexHtml = R\"KPHTML(${CONTENT})KPHTML\"; }\n")
