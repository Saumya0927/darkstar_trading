# A simulation run's identity names the build: the commit, whether the tree had changes, and the
# preset. Regenerated at every build; the header changes only when the identity does.
set(DARKSTAR_IDENTITY_DIR "${CMAKE_BINARY_DIR}/generated")
add_custom_target(darkstar_identity
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${PROJECT_SOURCE_DIR}
          -DOUT=${DARKSTAR_IDENTITY_DIR}/darkstar_identity.h -DPRESET=${DARKSTAR_PRESET}
          -P ${PROJECT_SOURCE_DIR}/cmake/identity_write.cmake
  BYPRODUCTS ${DARKSTAR_IDENTITY_DIR}/darkstar_identity.h
  VERBATIM)
