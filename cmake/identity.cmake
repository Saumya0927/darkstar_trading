# The build's identity for simulation runs: commit, whether the tree had changes, and preset.
# Checked every build. The header is rewritten only when the identity changes.
set(DARKSTAR_IDENTITY_DIR "${CMAKE_BINARY_DIR}/generated")
add_custom_target(darkstar_identity
  COMMAND ${CMAKE_COMMAND} -DSOURCE=${PROJECT_SOURCE_DIR}
          -DOUT=${DARKSTAR_IDENTITY_DIR}/darkstar_identity.h -DPRESET=${DARKSTAR_PRESET}
          -P ${PROJECT_SOURCE_DIR}/cmake/identity_write.cmake
  BYPRODUCTS ${DARKSTAR_IDENTITY_DIR}/darkstar_identity.h
  VERBATIM)
