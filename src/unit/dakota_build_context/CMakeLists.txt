include(DakotaUnitTest)

dakota_add_unit_test(NAME dakota_build_context
  SOURCES build_context.cpp
  LINK_DAKOTA_LIBS
  LINK_LIBS )
