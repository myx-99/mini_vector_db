# recursive files
FILE(GLOB_RECURSE MAIN_SOURCES ${PROJECT_SOURCE_DIR}/src/*/*.cpp
        ${PROJECT_SOURCE_DIR}/src/*/*/*.cpp
        ${PROJECT_SOURCE_DIR}/src/*/*/*/*.cpp
        ${PROJECT_SOURCE_DIR}/src/*/*.c
        ${PROJECT_SOURCE_DIR}/src/*/*/*.c
        )
SET(PARSER_SOURCES
        ${PROJECT_SOURCE_DIR}/src/parser/minisql_lex.c
        ${PROJECT_SOURCE_DIR}/src/parser/minisql_yacc.c
        ${PROJECT_SOURCE_DIR}/src/parser/parser.c
        ${PROJECT_SOURCE_DIR}/src/parser/syntax_tree.c
)
MESSAGE(STATUS "Source file lists: ${MAIN_SOURCES}")
MESSAGE(STATUS "Parser file lists: ${PARSER_SOURCES}")
ADD_LIBRARY(zSql SHARED ${MAIN_SOURCES} ${PARSER_SOURCES})
TARGET_LINK_LIBRARIES(zSql glog)

ADD_EXECUTABLE(main main.cpp)
TARGET_LINK_LIBRARIES(main glog zSql)