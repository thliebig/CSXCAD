
set( PUB_HEADERS
  ContinuousStructure.h
  CSPrimitives.h
  CSProperties.h
  CSRectGrid.h
  CSXCAD_Global.h
  CSObject.h
  ParameterObjects.h
  CSFunctionParser.h
  CSUseful.h
  ParameterCoord.h
  CSTransform.h
  CSBackgroundMaterial.h
  CSPrimPoint.h
  CSPrimBox.h
  CSPrimMultiBox.h
  CSPrimSphere.h
  CSPrimSphericalShell.h
  CSPrimCylinder.h
  CSPrimCylindricalShell.h
  CSPrimPolygon.h
  CSPrimLinPoly.h
  CSPrimRotPoly.h
  CSPrimPolyhedron.h
  CSPrimPolyhedronReader.h
  CSPrimCurve.h
  CSPrimWire.h
  CSPrimUserDefined.h
  CSPropUnknown.h
  CSPropMaterial.h
  CSPropDispersiveMaterial.h
  CSPropLorentzMaterial.h
  CSPropDebyeMaterial.h
  CSPropDiscMaterial.h
  CSPropLumpedElement.h
  CSPropAbsorbingBC.h
  CSPropMetal.h
  CSPropConductingSheet.h
  CSPropExcitation.h
  CSPropProbeBox.h
  CSPropDumpBox.h
  CSPropResBox.h
  CSModeData.h
)

set(SOURCES
  ContinuousStructure.cpp
  CSPrimitives.cpp
  CSProperties.cpp
  CSRectGrid.cpp
  ParameterObjects.cpp
  CSFunctionParser.cpp
  CSUseful.cpp
  ParameterCoord.cpp
  CSTransform.cpp
  CSObject.cpp
  CSPrimPoint.cpp
  CSPrimBox.cpp
  CSTriangles.cpp
  CSPrimMultiBox.cpp
  CSPrimSphere.cpp
  CSPrimSphericalShell.cpp
  CSPrimCylinder.cpp
  CSPrimCylindricalShell.cpp
  CSPrimPolygon.cpp
  CSPrimLinPoly.cpp
  CSPrimRotPoly.cpp
  CSPrimPolyhedron.cpp
  CSPrimPolyhedronReader.cpp
  CSPrimCurve.cpp
  CSPrimWire.cpp
  CSPrimUserDefined.cpp
  CSPropUnknown.cpp
  CSPropMaterial.cpp
  CSPropDispersiveMaterial.cpp
  CSPropLorentzMaterial.cpp
  CSPropDebyeMaterial.cpp
  CSPropDiscMaterial.cpp
  CSPropLumpedElement.cpp
  CSPropAbsorbingBC.cpp
  CSPropMetal.cpp
  CSPropConductingSheet.cpp
  CSPropExcitation.cpp
  CSPropProbeBox.cpp
  CSPropDumpBox.cpp
  CSPropResBox.cpp
  CSBackgroundMaterial.cpp
  CSModeData.cpp
)

# CSXCAD library
add_library( CSXCAD SHARED ${SOURCES} )

# "on the line" is an exact zero of a difference of products, which a fused
# multiply-add (the default of GCC and clang on ARM) rounds to something else
if (NOT MSVC)
  set_source_files_properties(CSTriangles.cpp PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")
endif()

TARGET_LINK_LIBRARIES( CSXCAD
  ${fparser_LIBRARIES}
  ${TinyXML_LIBRARIES}
  ${HDF5_LIBRARIES}
  ${HDF5_HL_LIBRARIES}
)

# not in a wheel, which has no symlinks: each name would be a full copy
if (NOT CSXCAD_BUNDLED)
# the minor version too: a minor release (0.x) can change the binary
# interface, code linked against CSXCAD must be rebuilt then
set_target_properties(CSXCAD PROPERTIES VERSION ${LIB_VERSION_STRING}
                                          SOVERSION ${LIB_VERSION_MAJOR}.${LIB_VERSION_MINOR})
endif()

if (WIN32)
    INSTALL(TARGETS CSXCAD RUNTIME DESTINATION ${CSXCAD_INSTALL_BINDIR} ARCHIVE DESTINATION ${CSXCAD_INSTALL_LIBDIR})
else()
    INSTALL(TARGETS CSXCAD DESTINATION ${CSXCAD_INSTALL_LIBDIR})
endif()

INSTALL(FILES ${PUB_HEADERS} DESTINATION ${CSXCAD_INSTALL_INCLUDEDIR}/CSXCAD)


