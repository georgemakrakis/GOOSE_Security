
set(sel-787-example_basic_SRCS
   sel-787-example_basic.c
)

IF(MSVC)
set_source_files_properties(${example_basic_SRCS}
                                       PROPERTIES LANGUAGE CXX)
ENDIF(MSVC)

add_executable(sel-787-example_basic
  ${example_basic_SRCS}
)

target_link_libraries(sel-787-example_basic
    iec61850
)
