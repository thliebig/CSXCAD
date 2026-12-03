# The Python package of the self-contained build (CSXCAD_BUNDLED): Cython
# modules and Python files below CSXCAD/, next to lib/ and include/. The
# usual build compiles the modules with setup.py instead.

find_package(Python COMPONENTS Interpreter Development.Module REQUIRED)

file(GLOB _pyx CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/CSXCAD/*.pyx)
file(GLOB _pxd CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/CSXCAD/*.pxd)
file(GLOB _py CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/CSXCAD/*.py)
# written by setup.py in the usual build
list(FILTER _py EXCLUDE REGEX "/__(fallback_)?version__\\.py$")

# the bindings include "CSXCAD/<header>", as from an installed CSXCAD
file(GLOB _headers ${PROJECT_SOURCE_DIR}/src/*.h)
file(COPY ${_headers} DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/include/CSXCAD)

if(APPLE)
  set(_rpath "@loader_path/lib")
else()
  set(_rpath "\$ORIGIN/lib")
endif()

foreach(_src ${_pyx})
  get_filename_component(_name ${_src} NAME_WE)
  set(_cpp ${CMAKE_CURRENT_BINARY_DIR}/CSXCAD/${_name}.cpp)
  add_custom_command(OUTPUT ${_cpp}
    COMMAND ${Python_EXECUTABLE} -m cython --cplus
            -I ${CMAKE_CURRENT_SOURCE_DIR} -o ${_cpp} ${_src}
    DEPENDS ${_src} ${_pxd}
    COMMENT "Cythonizing CSXCAD/${_name}.pyx"
    VERBATIM)
  # the module CSXCAD.CSXCAD would clash with the library target CSXCAD
  Python_add_library(pymod_${_name} MODULE WITH_SOABI ${_cpp})
  set_target_properties(pymod_${_name} PROPERTIES
    OUTPUT_NAME ${_name} INSTALL_RPATH "${_rpath}")
  target_include_directories(pymod_${_name} PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/include)
  target_link_libraries(pymod_${_name} PRIVATE CSXCAD)
  install(TARGETS pymod_${_name} LIBRARY DESTINATION CSXCAD RUNTIME DESTINATION CSXCAD)
endforeach()

# the .pxd files let other packages (openEMS) cimport CSXCAD
install(FILES ${_py} ${_pxd} DESTINATION CSXCAD)
