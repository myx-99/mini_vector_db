#include <cctype>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>
#include <regex>
#include <vector>



#include "common/minisql_runtime.h"
#include "executor/execute_engine.h"
#include "glog/logging.h"
#include "parser/syntax_tree_printer.h"
#include "utils/tree_file_mgr.h"

extern "C" {
int yyparse(void);
FILE *yyin;
#include "parser/minisql_lex.h"
#include "parser/parser.h"
}

void InitGoogleLog(char *argv) {
  FLAGS_logtostderr = true;
  FLAGS_colorlogtostderr = true;
  google::InitGoogleLogging(argv);
}

static void Trim(std::string &s) {
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) {
    s.pop_back();
  }
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) i++;
  if (i > 0) s.erase(0, i);
}

static bool StartsWithCI(const std::string &s, const char *prefix) {
  size_t n = strlen(prefix);
  if (s.size() < n) return false;
  for (size_t i = 0; i < n; i++) {
    if (std::tolower(static_cast<unsigned char>(s[i])) != std::tolower(static_cast<unsigned char>(prefix[i]))) {
      return false;
    }
  }
  return true;
}

static bool HandleSpecialCommand(ExecuteEngine &engine, std::string &sql) {
  Trim(sql);
  if (sql.empty()) return false;
  if (StartsWithCI(sql, "dump btree ")) {
    std::string args = sql.substr(11);
    if (!args.empty() && args.back() == ';') args.pop_back();
    std::istringstream iss(args);
    std::string table, index;
    iss >> table >> index;
    if (table.empty()) {
      std::cout << "Usage: dump btree <table> [index];" << std::endl;
      return true;
    }
    engine.ExecuteDumpBTree(table, index);
    return true;
  }
  if (StartsWithCI(sql, "vsearch ")) {
    std::string args = sql.substr(8);
    Trim(args);
    if (!args.empty() && args.back() == ';') args.pop_back();
    std::istringstream iss(args);
    std::string query_hex;
    int k = 5;
    iss >> query_hex >> k;
    if (query_hex.empty()) {
      std::cout << "Usage: VSEARCH <query_hex> <k>;" << std::endl;
      return true;
    }
    engine.ExecuteVectorSearch(query_hex, k);
    return true;
  }

  return false;
}

static dberr_t RunOneSql(ExecuteEngine &engine, const std::string &sql_in, TreeFileManagers *syntax_tree_file_mgr,
                         uint32_t *syntax_tree_id) {
  std::string sql = sql_in;
  Trim(sql);
  if (sql.empty()) return DB_SUCCESS;


  g_explain_only = false;
  if (StartsWithCI(sql, "explain ")) {
    g_explain_only = true;
    sql = sql.substr(8);
    Trim(sql);
  }

  if (HandleSpecialCommand(engine, sql)) {
    return DB_SUCCESS;
  }

  if (sql.back() != ';') sql.push_back(';');

  YY_BUFFER_STATE bp = yy_scan_string(sql.c_str());
  if (bp == nullptr) {
    LOG(ERROR) << "Failed to create yy buffer state.";
    return DB_FAILED;
  }
  yy_switch_to_buffer(bp);
  MinisqlParserInit();
  yyparse();

  if (MinisqlParserGetError()) {
    std::cout << MinisqlParserGetErrorMessage() << std::endl;
    MinisqlParserFinish();
    yy_delete_buffer(bp);
    yylex_destroy();
    return DB_FAILED;
  }

  if (!g_minisql_batch_mode) {
    std::cout << "[INFO] Sql syntax parse ok!\n";
    SyntaxTreePrinter printer(MinisqlGetParserRootNode());
    printer.PrintTree((*syntax_tree_file_mgr)[(*syntax_tree_id)++]);
  }

  auto result = engine.Execute(MinisqlGetParserRootNode());
  MinisqlParserFinish();
  yy_delete_buffer(bp);
  yylex_destroy();
  engine.ExecuteInformation(result);
  return result;
}

void InputCommand(char *input, const int len) {
  memset(input, 0, len);
  printf("minisql > ");
  int i = 0;
  char ch;
  while ((ch = getchar()) != ';') {
    input[i++] = ch;
  }
  input[i] = ch;
  getchar();
}

int main(int argc, char **argv) {
  InitGoogleLog(argv[0]);
  ExecuteEngine engine;
  TreeFileManagers syntax_tree_file_mgr("syntax_tree_");
  uint32_t syntax_tree_id = 0;

  if (argc >= 2 && strcmp(argv[1], "-q") == 0) {
    g_minisql_batch_mode = true;
    for (int i = 2; i < argc; i++) {
      if (RunOneSql(engine, argv[i], &syntax_tree_file_mgr, &syntax_tree_id) == DB_QUIT) break;
    }
    return 0;
  }

  if (argc >= 2 && (strcmp(argv[1], "--batch") == 0 || strcmp(argv[1], "-b") == 0)) {
    g_minisql_batch_mode = true;
    std::string line;
    line.reserve(8192);
    while (std::getline(std::cin, line)) {
      Trim(line);
      if (line.empty()) continue;
      if (RunOneSql(engine, line, &syntax_tree_file_mgr, &syntax_tree_id) == DB_QUIT) break;
    }
    return 0;
  }

  const int buf_size = 8192;
  char cmd[buf_size];
  while (true) {
    InputCommand(cmd, buf_size);
    if (RunOneSql(engine, cmd, &syntax_tree_file_mgr, &syntax_tree_id) == DB_QUIT) break;
  }
  return 0;
}
