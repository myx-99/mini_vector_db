#include "executor/execute_engine.h"

#include "concurrency/txn_manager.h"
#include "recovery/log_manager.h"
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <algorithm>
#include <chrono>
#include <cctype>
#include <fstream>

#include "common/minisql_runtime.h"
#include "common/query_stats.h"
#include "common/result_writer.h"
#include "index/b_plus_tree_index.h"
#include "record/column.h"
#include "recovery/log_rec.h"

extern "C" {
int yyparse(void);
#include "parser/minisql_lex.h"
#include "parser/parser.h"
}

#include "executor/executors/delete_executor.h"
#include "executor/executors/index_scan_executor.h"
#include "executor/executors/insert_executor.h"
#include "executor/executors/seq_scan_executor.h"
#include "executor/executors/update_executor.h"
#include "executor/executors/values_executor.h"
#include "glog/logging.h"
#include "planner/planner.h"
#include "utils/utils.h"
#include "common/vector_distance.h"
#include "storage/table_iterator.h"
#include <cstdint>

ExecuteEngine::ExecuteEngine() {
  char path[] = "./databases";
  DIR *dir;
  if ((dir = opendir(path)) == nullptr) {
    mkdir("./databases");
    dir = opendir(path);
  }
  struct dirent *stdir;
  while ((stdir = readdir(dir)) != nullptr) {
    if (strcmp(stdir->d_name, ".") == 0 || strcmp(stdir->d_name, "..") == 0 || stdir->d_name[0] == '.') {
      continue;
    }
    if (strstr(stdir->d_name, ".heap") != nullptr || strchr(stdir->d_name, '.') != nullptr) {
      continue;
    }
    dbs_[stdir->d_name] = new DBStorageEngine(stdir->d_name, false);
  }
  closedir(dir);
}

std::unique_ptr<AbstractExecutor> ExecuteEngine::CreateExecutor(ExecuteContext *exec_ctx,
                                                                const AbstractPlanNodeRef &plan) {
  switch (plan->GetType()) {
    // Create a new sequential scan executor
    case PlanType::SeqScan: {
      return std::make_unique<SeqScanExecutor>(exec_ctx, dynamic_cast<const SeqScanPlanNode *>(plan.get()));
    }
    // Create a new index scan executor
    case PlanType::IndexScan: {
      return std::make_unique<IndexScanExecutor>(exec_ctx, dynamic_cast<const IndexScanPlanNode *>(plan.get()));
    }
    // Create a new update executor
    case PlanType::Update: {
      auto update_plan = dynamic_cast<const UpdatePlanNode *>(plan.get());
      auto child_executor = CreateExecutor(exec_ctx, update_plan->GetChildPlan());
      return std::make_unique<UpdateExecutor>(exec_ctx, update_plan, std::move(child_executor));
    }
      // Create a new delete executor
    case PlanType::Delete: {
      auto delete_plan = dynamic_cast<const DeletePlanNode *>(plan.get());
      auto child_executor = CreateExecutor(exec_ctx, delete_plan->GetChildPlan());
      return std::make_unique<DeleteExecutor>(exec_ctx, delete_plan, std::move(child_executor));
    }
    case PlanType::Insert: {
      auto insert_plan = dynamic_cast<const InsertPlanNode *>(plan.get());
      auto child_executor = CreateExecutor(exec_ctx, insert_plan->GetChildPlan());
      return std::make_unique<InsertExecutor>(exec_ctx, insert_plan, std::move(child_executor));
    }
    case PlanType::Values: {
      return std::make_unique<ValuesExecutor>(exec_ctx, dynamic_cast<const ValuesPlanNode *>(plan.get()));
    }
    default:
      throw std::logic_error("Unsupported plan type.");
  }
}

dberr_t ExecuteEngine::ExecutePlan(const AbstractPlanNodeRef &plan, std::vector<Row> *result_set, Txn *txn,
                                   ExecuteContext *exec_ctx) {
  // Construct the executor for the abstract plan node
  auto executor = CreateExecutor(exec_ctx, plan);

  try {
    executor->Init();
    RowId rid{};
    Row row{};
    while (executor->Next(&row, &rid)) {
      if (result_set != nullptr) {
        result_set->push_back(row);
      }
    }
  } catch (const exception &ex) {
    std::cout << "Error Encountered in Executor Execution: " << ex.what() << std::endl;
    if (result_set != nullptr) {
      result_set->clear();
    }
    return DB_FAILED;
  }
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::Execute(pSyntaxNode ast) {
  if (ast == nullptr) {
    return DB_FAILED;
  }
  auto start_time = std::chrono::system_clock::now();
  unique_ptr<ExecuteContext> context(nullptr);
  if (!current_db_.empty()) context = dbs_[current_db_]->MakeExecuteContext(nullptr);
  switch (ast->type_) {
    case kNodeCreateDB:
      return ExecuteCreateDatabase(ast, context.get());
    case kNodeDropDB:
      return ExecuteDropDatabase(ast, context.get());
    case kNodeShowDB:
      return ExecuteShowDatabases(ast, context.get());
    case kNodeUseDB:
      return ExecuteUseDatabase(ast, context.get());
    case kNodeShowTables:
      return ExecuteShowTables(ast, context.get());
    case kNodeCreateTable:
      return ExecuteCreateTable(ast, context.get());
    case kNodeDropTable:
      return ExecuteDropTable(ast, context.get());
    case kNodeShowIndexes:
      return ExecuteShowIndexes(ast, context.get());
    case kNodeCreateIndex:
      return ExecuteCreateIndex(ast, context.get());
    case kNodeDropIndex:
      return ExecuteDropIndex(ast, context.get());
    case kNodeTrxBegin:
      return ExecuteTrxBegin(ast, context.get());
    case kNodeTrxCommit:
      return ExecuteTrxCommit(ast, context.get());
    case kNodeTrxRollback:
      return ExecuteTrxRollback(ast, context.get());
    case kNodeExecFile:
      return ExecuteExecfile(ast, context.get());
    case kNodeQuit:
      return ExecuteQuit(ast, context.get());
    default:
      break;
  }
  QueryStats::Reset();
  Planner planner(context.get());
  std::vector<Row> result_set{};
  try {
    planner.PlanQuery(ast);
    if (g_explain_only) {
      const char *plan_name = "Other";
      if (planner.plan_->GetType() == PlanType::IndexScan) plan_name = "IndexScan";
      else if (planner.plan_->GetType() == PlanType::SeqScan) plan_name = "SeqScan";
      size_t bpm_used = 0;
      if (context != nullptr) bpm_used = context->GetBufferPoolManager()->GetUsedFrameCount();
      std::cout << "+------------------+\n| EXPLAIN PLAN     |\n+------------------+\n| " << plan_name
                << " |\n+------------------+\n";
      if (g_minisql_batch_mode) {
        std::cout << "@@MINISQL plan=" << plan_name << " ms=0 rows=0 lsn=" << LogRec::next_lsn_ << " fetch=0 hit=0"
                  << " bpm_used=" << bpm_used << " explain=1@@\n";
      }
      g_explain_only = false;
      if (ast->type_ == kNodeSelect) delete planner.plan_->OutputSchema();
      return DB_SUCCESS;
    }
    ExecutePlan(planner.plan_, &result_set, GetCurrentTxn(), context.get());
  } catch (const exception &ex) {
    std::cout << "Error Encountered in Planner: " << ex.what() << std::endl;
    return DB_FAILED;
  }
  auto stop_time = std::chrono::system_clock::now();
  double duration_time =
      double((std::chrono::duration_cast<std::chrono::milliseconds>(stop_time - start_time)).count());
  // Return the result set as string.
  std::stringstream ss;
  ResultWriter writer(ss);

  if (planner.plan_->GetType() == PlanType::SeqScan || planner.plan_->GetType() == PlanType::IndexScan) {
    auto schema = planner.plan_->OutputSchema();
    auto num_of_columns = schema->GetColumnCount();
    if (!result_set.empty()) {
      // find the max width for each column
      vector<int> data_width(num_of_columns, 0);
      for (const auto &row : result_set) {
        for (uint32_t i = 0; i < num_of_columns; i++) {
          data_width[i] = max(data_width[i], int(row.GetField(i)->toString().size()));
        }
      }
      int k = 0;
      for (const auto &column : schema->GetColumns()) {
        data_width[k] = max(data_width[k], int(column->GetName().length()));
        k++;
      }
      // Generate header for the result set.
      writer.Divider(data_width);
      k = 0;
      writer.BeginRow();
      for (const auto &column : schema->GetColumns()) {
        writer.WriteHeaderCell(column->GetName(), data_width[k++]);
      }
      writer.EndRow();
      writer.Divider(data_width);

      // Transforming result set into strings.
      for (const auto &row : result_set) {
        writer.BeginRow();
        for (uint32_t i = 0; i < schema->GetColumnCount(); i++) {
          writer.WriteCell(row.GetField(i)->toString(), data_width[i]);
        }
        writer.EndRow();
      }
      writer.Divider(data_width);
    }
    writer.EndInformation(result_set.size(), duration_time, true);
  } else {
    writer.EndInformation(result_set.size(), duration_time, false);
  }
  std::cout << writer.stream_.rdbuf();
  if (g_minisql_batch_mode && (planner.plan_->GetType() == PlanType::SeqScan || planner.plan_->GetType() == PlanType::IndexScan)) {
    const char *plan_name = planner.plan_->GetType() == PlanType::IndexScan ? "IndexScan" : "SeqScan";
    lsn_t lsn = LogRec::next_lsn_;
    size_t bpm_used = 0;
    if (context != nullptr) bpm_used = context->GetBufferPoolManager()->GetUsedFrameCount();
    std::cout << "@@MINISQL plan=" << plan_name << " ms=" << static_cast<int>(duration_time) << " rows="
              << result_set.size() << " lsn=" << lsn << " fetch=" << QueryStats::fetch_count
              << " hit=" << QueryStats::hit_count << " bpm_used=" << bpm_used << " explain=0@@\n";
  }
  // todo:: use shared_ptr for schema
  if (ast->type_ == kNodeSelect) delete planner.plan_->OutputSchema();
  return DB_SUCCESS;
}

void ExecuteEngine::ExecuteInformation(dberr_t result) {
  switch (result) {
    case DB_ALREADY_EXIST:
      cout << "Database already exists." << endl;
      break;
    case DB_NOT_EXIST:
      cout << "Database not exists." << endl;
      break;
    case DB_TABLE_ALREADY_EXIST:
      cout << "Table already exists." << endl;
      break;
    case DB_TABLE_NOT_EXIST:
      cout << "Table not exists." << endl;
      break;
    case DB_INDEX_ALREADY_EXIST:
      cout << "Index already exists." << endl;
      break;
    case DB_INDEX_NOT_FOUND:
      cout << "Index not exists." << endl;
      break;
    case DB_COLUMN_NAME_NOT_EXIST:
      cout << "Column not exists." << endl;
      break;
    case DB_KEY_NOT_FOUND:
      cout << "Key not exists." << endl;
      break;
    case DB_QUIT:
      cout << "Bye." << endl;
      break;
    default:
      break;
  }
}

dberr_t ExecuteEngine::ExecuteCreateDatabase(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteCreateDatabase" << std::endl;
#endif
  string db_name = ast->child_->val_;
  if (dbs_.find(db_name) != dbs_.end()) {
    return DB_ALREADY_EXIST;
  }
  dbs_.insert(make_pair(db_name, new DBStorageEngine(db_name, true)));
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteDropDatabase(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteDropDatabase" << std::endl;
#endif
  string db_name = ast->child_->val_;
  if (dbs_.find(db_name) == dbs_.end()) {
    return DB_NOT_EXIST;
  }
  remove(("./databases/" + db_name).c_str());
  delete dbs_[db_name];
  dbs_.erase(db_name);
  if (db_name == current_db_)
    current_db_ = "";
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteShowDatabases(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteShowDatabases" << std::endl;
#endif
  if (dbs_.empty()) {
    cout << "Empty set (0.00 sec)" << endl;
    return DB_SUCCESS;
  }
  int max_width = 8;
  for (const auto &itr : dbs_) {
    if (itr.first.length() > max_width) max_width = itr.first.length();
  }
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  cout << "| " << std::left << setfill(' ') << setw(max_width) << "Database"
       << " |" << endl;
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  for (const auto &itr : dbs_) {
    cout << "| " << std::left << setfill(' ') << setw(max_width) << itr.first << " |" << endl;
  }
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteUseDatabase(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteUseDatabase" << std::endl;
#endif
  string db_name = ast->child_->val_;
  if (dbs_.find(db_name) != dbs_.end()) {
    current_db_ = db_name;
    cout << "Database changed" << endl;
    return DB_SUCCESS;
  }
  return DB_NOT_EXIST;
}

dberr_t ExecuteEngine::ExecuteShowTables(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteShowTables" << std::endl;
#endif
  if (current_db_.empty()) {
    cout << "No database selected" << endl;
    return DB_FAILED;
  }
  vector<TableInfo *> tables;
  if (dbs_[current_db_]->catalog_mgr_->GetTables(tables) == DB_FAILED) {
    cout << "Empty set (0.00 sec)" << endl;
    return DB_FAILED;
  }
  string table_in_db("Tables_in_" + current_db_);
  size_t max_width = table_in_db.length();
  for (const auto &itr : tables) {
    if (itr->GetTableName().length() > max_width) max_width = itr->GetTableName().length();
  }
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  cout << "| " << std::left << setfill(' ') << setw(max_width) << table_in_db << " |" << endl;
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  for (const auto &itr : tables) {
    cout << "| " << std::left << setfill(' ') << setw(max_width) << itr->GetTableName() << " |" << endl;
  }
  cout << "+" << setfill('-') << setw(max_width + 2) << ""
       << "+" << endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteCreateTable(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteCreateTable" << std::endl;
#endif
  if (current_db_.empty() || dbs_.find(current_db_) == dbs_.end()) {
    cout << "No database selected" << endl;
    return DB_FAILED;
  }
  string table_name = ast->child_->val_;
  std::vector<Column *> columns;
  std::vector<std::vector<std::string>> unique_indexes;
  uint32_t column_index = 0;

  auto node = ast->child_->next_->child_;
  while (node != nullptr && node->type_ != kNodeColumnList) {
    bool nullable = true;
    bool unique = false;
    if (node->val_ != nullptr && string(node->val_) == "unique") {
      unique = true;
      unique_indexes.push_back({string(node->child_->val_)});
    }
    string column_name = node->child_->val_;
    string column_type = node->child_->next_->val_;
    if (column_type == "char") {
      uint32_t column_length = static_cast<uint32_t>(atoi(node->child_->next_->child_->val_));
      columns.push_back(new Column(column_name, TypeId::kTypeChar, column_length, column_index++, nullable, unique));
    } else if (column_type == "int") {
      columns.push_back(new Column(column_name, TypeId::kTypeInt, column_index++, nullable, unique));
    } else if (column_type == "float") {
      columns.push_back(new Column(column_name, TypeId::kTypeFloat, column_index++, nullable, unique));
    }
    node = node->next_;
  }

  auto *table_schema = new TableSchema(columns);
  TableInfo *table_info = nullptr;
  dberr_t ret = dbs_[current_db_]->catalog_mgr_->CreateTable(table_name, table_schema, nullptr, table_info);
  if (ret == DB_TABLE_ALREADY_EXIST) {
    cout << "Table already exists." << endl;
    return DB_FAILED;
  }
  if (ret != DB_SUCCESS) {
    return DB_FAILED;
  }

  if (node != nullptr) {
    std::vector<std::string> primary_keys;
    for (auto pk = node->child_; pk != nullptr; pk = pk->next_) {
      primary_keys.emplace_back(pk->val_);
    }
    if (!primary_keys.empty()) {
      IndexInfo *pk_index = nullptr;
      string pk_index_name = table_name + "_PRIMARY";
      if (dbs_[current_db_]->catalog_mgr_->CreateIndex(table_name, pk_index_name, primary_keys, nullptr, pk_index,
                                                        "bptree") != DB_SUCCESS) {
        return DB_FAILED;
      }
    }
  }

  for (const auto &unique_cols : unique_indexes) {
    IndexInfo *unique_index = nullptr;
    string unique_index_name = table_name + "_UNI_" + unique_cols[0];
    if (dbs_[current_db_]->catalog_mgr_->CreateIndex(table_name, unique_index_name, unique_cols, nullptr, unique_index,
                                                    "bptree") != DB_SUCCESS) {
      return DB_FAILED;
    }
  }
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteDropTable(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteDropTable" << std::endl;
#endif
  (void)context;
  if (current_db_.empty()) {
    return DB_FAILED;
  }
  string table_name = ast->child_->val_;
  dberr_t ret = dbs_[current_db_]->catalog_mgr_->DropTable(table_name);
  ExecuteInformation(ret);
  return ret;
}

dberr_t ExecuteEngine::ExecuteShowIndexes(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteShowIndexes" << std::endl;
#endif
  (void)context;
  if (current_db_.empty()) {
    cout << "No database selected" << endl;
    return DB_FAILED;
  }
  std::vector<TableInfo *> tables;
  if (dbs_[current_db_]->catalog_mgr_->GetTables(tables) != DB_SUCCESS) {
    cout << "Empty set (0.00 sec)" << endl;
    return DB_SUCCESS;
  }
  std::vector<IndexInfo *> indexes;
  for (auto *table : tables) {
    if (dbs_[current_db_]->catalog_mgr_->GetTableIndexes(table->GetTableName(), indexes) != DB_SUCCESS) {
      return DB_FAILED;
    }
  }
  if (indexes.empty()) {
    cout << "Empty set (0.00 sec)" << endl;
    return DB_SUCCESS;
  }
  size_t max_width = 5;
  for (auto *index : indexes) {
    max_width = std::max(max_width, index->GetIndexName().size());
  }
  cout << "+" << setfill('-') << setw(static_cast<int>(max_width + 2)) << "" << "+" << endl;
  cout << "| " << std::left << setfill(' ') << setw(static_cast<int>(max_width)) << "Index" << " |" << endl;
  cout << "+" << setfill('-') << setw(static_cast<int>(max_width + 2)) << "" << "+" << endl;
  for (auto *index : indexes) {
    cout << "| " << std::left << setfill(' ') << setw(static_cast<int>(max_width)) << index->GetIndexName() << " |"
         << endl;
  }
  cout << "+" << setfill('-') << setw(static_cast<int>(max_width + 2)) << "" << "+" << endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteCreateIndex(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteCreateIndex" << std::endl;
#endif
  (void)context;
  if (current_db_.empty()) {
    return DB_FAILED;
  }
  string index_name = ast->child_->val_;
  string table_name = ast->child_->next_->val_;
  ast = ast->child_->next_->next_;
  ASSERT(ast->type_ == kNodeColumnList, "expected column list in create index");
  std::vector<std::string> index_keys;
  for (auto key_node = ast->child_; key_node != nullptr; key_node = key_node->next_) {
    index_keys.emplace_back(key_node->val_);
  }

  TableInfo *table_info = nullptr;
  if (dbs_[current_db_]->catalog_mgr_->GetTable(table_name, table_info) != DB_SUCCESS) {
    return DB_TABLE_NOT_EXIST;
  }

  bool has_unique_col = false;
  for (const auto &key : index_keys) {
    uint32_t col_idx;
    if (table_info->GetSchema()->GetColumnIndex(key, col_idx) == DB_COLUMN_NAME_NOT_EXIST) {
      return DB_COLUMN_NAME_NOT_EXIST;
    }
    if (table_info->GetSchema()->GetColumn(col_idx)->IsUnique()) {
      has_unique_col = true;
    }
  }
  if (!has_unique_col) {
    cout << "Index must include at least one unique column." << endl;
    return DB_FAILED;
  }

  string index_type = "bptree";
  if (ast->next_ != nullptr && ast->next_->type_ == kNodeIndexType) {
    index_type = ast->next_->child_->val_;
    std::transform(index_type.begin(), index_type.end(), index_type.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (index_type != "bptree") {
      cout << "Only bptree index is supported." << endl;
      return DB_FAILED;
    }
  }

  IndexInfo *index_info = nullptr;
  dberr_t ret =
      dbs_[current_db_]->catalog_mgr_->CreateIndex(table_name, index_name, index_keys, nullptr, index_info, index_type);
  if (ret != DB_SUCCESS) {
    ExecuteInformation(ret);
    return ret;
  }

  std::vector<uint32_t> col_indices;
  col_indices.reserve(index_keys.size());
  for (const auto &key : index_keys) {
    uint32_t col_idx;
    table_info->GetSchema()->GetColumnIndex(key, col_idx);
    col_indices.push_back(col_idx);
  }
  for (auto iter = table_info->GetTableHeap()->Begin(nullptr); iter != table_info->GetTableHeap()->End(); ++iter) {
    std::vector<Field> fields;
    for (uint32_t col_idx : col_indices) {
      fields.emplace_back(*iter->GetField(col_idx));
    }
    Row index_row(fields);
    index_info->GetIndex()->InsertEntry(index_row, iter->GetRowId(), nullptr);
  }
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteDropIndex(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteDropIndex" << std::endl;
#endif
  (void)context;
  if (current_db_.empty()) {
    return DB_FAILED;
  }
  string index_name = ast->child_->val_;
  std::vector<TableInfo *> tables;
  dbs_[current_db_]->catalog_mgr_->GetTables(tables);
  for (auto *table : tables) {
    if (dbs_[current_db_]->catalog_mgr_->DropIndex(table->GetTableName(), index_name) == DB_SUCCESS) {
      return DB_SUCCESS;
    }
  }
  return DB_INDEX_NOT_FOUND;
}

Txn *ExecuteEngine::GetCurrentTxn() {
  if (current_db_.empty()) {
    return nullptr;
  }
  auto it = current_txns_.find(current_db_);
  if (it == current_txns_.end()) {
    return nullptr;
  }
  return it->second;
}

dberr_t ExecuteEngine::ExecuteTrxBegin(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteTrxBegin" << std::endl;
#endif
  (void)ast;
  (void)context;
  if (current_db_.empty() || dbs_.find(current_db_) == dbs_.end()) {
    return DB_FAILED;
  }
  if (current_txns_.find(current_db_) != current_txns_.end()) {
    return DB_FAILED;
  }
  DBStorageEngine *engine = dbs_[current_db_];
  Txn *txn = engine->GetTxnManager()->Begin(nullptr, IsolationLevel::kReadCommitted);
  engine->GetLogManager()->LogBegin(txn);
  current_txns_[current_db_] = txn;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteTrxCommit(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteTrxCommit" << std::endl;
#endif
  (void)ast;
  (void)context;
  auto it = current_txns_.find(current_db_);
  if (it == current_txns_.end()) {
    return DB_FAILED;
  }
  DBStorageEngine *engine = dbs_[current_db_];
  Txn *txn = it->second;
  engine->GetLogManager()->LogCommit(txn);
  engine->GetTxnManager()->Commit(txn);
  delete txn;
  current_txns_.erase(it);
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteTrxRollback(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteTrxRollback" << std::endl;
#endif
  (void)ast;
  (void)context;
  auto it = current_txns_.find(current_db_);
  if (it == current_txns_.end()) {
    return DB_FAILED;
  }
  DBStorageEngine *engine = dbs_[current_db_];
  Txn *txn = it->second;
  engine->GetLogManager()->LogAbort(txn);
  engine->GetTxnManager()->Abort(txn);
  delete txn;
  current_txns_.erase(it);
  return DB_SUCCESS;
}

namespace {

bool IsBlankSqlStatement(const std::string &sql) {
  for (char c : sql) {
    if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != '\f' && c != '\v' && c != ';') {
      return false;
    }
  }
  return true;
}

}  // namespace

dberr_t ExecuteEngine::ExecuteExecfile(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteExecfile" << std::endl;
#endif
  (void)context;
  string file_path = ast->child_->val_;
  ifstream fin(file_path);
  if (!fin.is_open()) {
    cout << "No file \"" << file_path << "\"!" << endl;
    return DB_FAILED;
  }

  std::string cmd;
  char ch = 0;
  while (fin.get(ch)) {
    if (ch == '\r') {
      continue;
    }
    if (ch != ';') {
      cmd.push_back(ch);
      continue;
    }
    cmd.push_back(';');

    if (IsBlankSqlStatement(cmd)) {
      cmd.clear();
      continue;
    }

    YY_BUFFER_STATE bp = yy_scan_string(cmd.c_str());
    if (bp == nullptr) {
      return DB_FAILED;
    }
    yy_switch_to_buffer(bp);
    MinisqlParserInit();
    yyparse();
    if (MinisqlParserGetError()) {
      cout << "syntax error in cmd: " << cmd << endl;
      printf("%s\n", MinisqlParserGetErrorMessage());
      MinisqlParserFinish();
      yy_delete_buffer(bp);
      return DB_FAILED;
    }
    dberr_t result = Execute(MinisqlGetParserRootNode());
    MinisqlParserFinish();
    yy_delete_buffer(bp);
    if (result != DB_SUCCESS && result != DB_QUIT) {
      cout << "SQL execute error in \"" << cmd << "\" !" << endl;
      return DB_FAILED;
    }
    if (result == DB_QUIT) {
      break;
    }
    cmd.clear();
  }
  cout << "Execute file \"" << file_path << "\" success!" << endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteDumpBTree(const std::string &table_name, const std::string &index_name) {
  if (current_db_.empty() || dbs_.find(current_db_) == dbs_.end()) {
    std::cout << "No database selected" << std::endl;
    return DB_FAILED;
  }
  std::vector<IndexInfo *> indexes;
  if (dbs_[current_db_]->catalog_mgr_->GetTableIndexes(table_name, indexes) != DB_SUCCESS || indexes.empty()) {
    std::cout << "No index on table " << table_name << std::endl;
    return DB_FAILED;
  }
  IndexInfo *target = indexes[0];
  for (auto *idx : indexes) {
    if (!index_name.empty() && idx->GetIndexName() == index_name) {
      target = idx;
      break;
    }
  }
  auto *bptree_index = dynamic_cast<BPlusTreeIndex *>(target->GetIndex());
  if (bptree_index == nullptr) {
    std::cout << "Not a bptree index" << std::endl;
    return DB_FAILED;
  }
  std::cout << "@@BTREE_JSON";
  bptree_index->DumpTreeJson(std::cout);
  std::cout << "@@" << std::endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteVectorSearch(const std::string &query_hex, int k) {
  if (current_db_.empty() || dbs_.find(current_db_) == dbs_.end()) {
    std::cout << "No database selected" << std::endl;
    return DB_FAILED;
  }
  auto *catalog = dbs_[current_db_]->catalog_mgr_;
  std::vector<TableInfo *> tables;
  catalog->GetTables(tables);
  if (tables.empty()) {
    std::cout << "No tables in database" << std::endl;
    return DB_FAILED;
  }
  TableInfo *table_info = tables[0];
  auto *heap = table_info->GetTableHeap();
  auto *txn_mgr = dbs_[current_db_]->GetTxnManager();
  auto *txn = txn_mgr->Begin(nullptr, IsolationLevel::kReadCommitted);

  // Decode query vector from hex
  std::string hex = query_hex;
  if (hex.size() % 2 != 0) hex = "0" + hex;
  std::vector<uint8_t> bytes(hex.size() / 2);
  for (size_t i = 0; i < bytes.size(); i++) {
    unsigned int byte;
    sscanf(hex.c_str() + i * 2, "%2x", &byte);
    bytes[i] = static_cast<uint8_t>(byte);
  }
  if (bytes.size() < 4) {
    std::cout << "Invalid query vector: too short" << std::endl;
    delete txn;
    return DB_FAILED;
  }
  uint32_t query_dim = *reinterpret_cast<uint32_t *>(bytes.data());
  if (bytes.size() < 4 + query_dim * 4) {
    std::cout << "Invalid query vector: size mismatch" << std::endl;
    delete txn;
    return DB_FAILED;
  }
  auto *query_floats = reinterpret_cast<float *>(bytes.data() + 4);

  // Get schema and embedding column index
  auto *schema = table_info->GetSchema();
  uint32_t emb_col = schema->GetColumnCount() - 1;

  // Scan all rows
  struct ScoredRow {
    float score;
    std::string id, user_task, final_answer, files_changed, created_at;
  };
  std::vector<ScoredRow> results;

  auto it = heap->Begin(txn);
  auto end = heap->End();
  while (it != end) {
    Row &iter_row = *it;
    auto *emb_field = iter_row.GetField(emb_col);
    if (emb_field != nullptr && !emb_field->IsNull()) {
      std::string emb_hex(emb_field->GetData(), emb_field->GetLength());
      if (emb_hex.size() >= 8) {
        std::vector<uint8_t> emb_bytes(emb_hex.size() / 2);
        for (size_t i = 0; i < emb_bytes.size(); i++) {
          unsigned int byte;
          sscanf(emb_hex.c_str() + i * 2, "%2x", &byte);
          emb_bytes[i] = static_cast<uint8_t>(byte);
        }
        if (emb_bytes.size() >= 4) {
          uint32_t dim = *reinterpret_cast<uint32_t *>(emb_bytes.data());
          if (dim == query_dim && emb_bytes.size() >= 4 + dim * 4) {
            auto *emb_floats = reinterpret_cast<float *>(emb_bytes.data() + 4);
            float cos_dist = VectorDistance::CosineDistance(query_floats, emb_floats, dim);
            float cos_sim = 1.0f - cos_dist;
            if (cos_sim < 0.0f) cos_sim = 0.0f;
            if (cos_sim > 1.0f) cos_sim = 1.0f;

            ScoredRow sr;
            sr.score = cos_sim;
            for (uint32_t c = 0; c < emb_col && c < 5; c++) {
              auto *f = iter_row.GetField(c);
              std::string val = f ? std::string(f->GetData(), f->GetLength()) : "";
              switch (c) {
                case 0: sr.id = val; break;
                case 1: sr.user_task = val; break;
                case 2: sr.final_answer = val; break;
                case 3: sr.files_changed = val; break;
                case 4: sr.created_at = val; break;
              }
            }
            results.push_back(sr);
          }
        }
      }
    }
    ++it;
  }
  delete txn;

  // Sort by score descending
  std::sort(results.begin(), results.end(),
            [](const ScoredRow &a, const ScoredRow &b) { return a.score > b.score; });

  // Output top-k
  int count = std::min(k, static_cast<int>(results.size()));
  std::cout << "@@VSEARCH_RESULT@@" << std::endl;
  for (int i = 0; i < count; i++) {
    auto &sr = results[i];
    // Escape pipes and newlines
    auto esc = [](std::string s) {
      for (size_t ci = 0; ci < s.size(); ci++) {
        if (s[ci] == '\n' || s[ci] == '\r') s[ci] = ' ';
        if (s[ci] == '|') s[ci] = '/';
      }
      return s;
    };
    std::cout << sr.id << "|" << sr.score << "|"
              << esc(sr.user_task) << "|" << esc(sr.final_answer) << "|"
              << esc(sr.files_changed) << "|" << esc(sr.created_at) << std::endl;
  }
  std::cout << "@@END@@" << std::endl;
  return DB_SUCCESS;
}

dberr_t ExecuteEngine::ExecuteQuit(pSyntaxNode ast, ExecuteContext *context) {
#ifdef ENABLE_EXECUTE_DEBUG
  LOG(INFO) << "ExecuteQuit" << std::endl;
#endif
  (void)ast;
  (void)context;
  return DB_QUIT;
}
