include(DakotaUnitTest)

dakota_add_unit_test(NAME dakota_batch_readers
  SOURCES batch_readers.cpp
  LINK_DAKOTA_LIBS
  LINK_LIBS )
