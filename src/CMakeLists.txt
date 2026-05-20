ENABLE_LANGUAGE(C)

# recursive files
FILE(GLOB_RECURSE MAIN_SOURCES ${PROJECT_SOURCE_DIR}/src/*/*.cpp
        ${PROJECT_SOURCE_DIR}/src/*/*/*.cpp
        ${PROJECT_SOURCE_DIR}/src/*/*/*/*.cpp
        ${PROJECT_SOURCE_DIR}/src/*/*.c
        ${PROJECT_SOURCE_DIR}/src/*/*/*.c
        )
# Part6: recovery_manager.cpp may be missed if cmake was run before the file existed
list(APPEND MAIN_SOURCES ${PROJECT_SOURCE_DIR}/src/recovery/recovery_manager.cpp)
SET(PARSER_SOURCES
        ${PROJECT_SOURCE_DIR}/src/parser/minisql_lex.c
        ${PROJECT_SOURCE_DIR}/src/parser/minisql_yacc.c
        ${PROJECT_SOURCE_DIR}/src/parser/parser.c
        ${PROJECT_SOURCE_DIR}/src/parser/syntax_tree.c
)
MESSAGE(STATUS "Source file lists: ${MAIN_SOURCES}")
MESSAGE(STATUS "Parser file lists: ${PARSER_SOURCES}")
ADD_LIBRARY(zSql SHARED ${MAIN_SOURCES} ${PARSER_SOURCES})
SET_SOURCE_FILES_PROPERTIES(${PARSER_SOURCES} PROPERTIES LANGUAGE C)
TARGET_LINK_LIBRARIES(zSql glog)
IF(UNIX)
  TARGET_LINK_OPTIONS(zSql PRIVATE "-Wl,-z,defs")
ENDIF()

ADD_EXECUTABLE(main main.cpp)
TARGET_LINK_LIBRARIES(main glog zSql)