# fparser and TinyXML for the self-contained build (CSXCAD_BUNDLED), see
# README.md. Distinct library names, so that a fparser or TinyXML of the
# system already loaded in the process is never taken for these.

add_library(csxcad_fparser SHARED fparser/fparser.cc fparser/fpoptimizer.cc)
target_include_directories(csxcad_fparser PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/fparser)
# fparser has no export macros; its own Windows builds export everything too
set_target_properties(csxcad_fparser PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)

add_library(csxcad_tinyxml SHARED
  tinyxml/tinyxml.cpp tinyxml/tinyxmlerror.cpp tinyxml/tinyxmlparser.cpp)
target_include_directories(csxcad_tinyxml PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tinyxml)
set_target_properties(csxcad_tinyxml PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)

install(TARGETS csxcad_fparser csxcad_tinyxml
  RUNTIME DESTINATION ${CSXCAD_INSTALL_BINDIR}
  LIBRARY DESTINATION ${CSXCAD_INSTALL_LIBDIR}
  ARCHIVE DESTINATION ${CSXCAD_INSTALL_LIBDIR})
install(FILES fparser/fparser.hh tinyxml/tinyxml.h DESTINATION ${CSXCAD_INSTALL_INCLUDEDIR})
