#!/usr/bin/env bash
# 截图用测试脚本 — 在 WSL 终端中运行: bash screenshots/run_tests.sh
# 每个实验跑完后会暂停，等你截图后再继续

set -e
PROJECT="/mnt/c/Users/Administrator/Desktop/minisql"
RUN_DIR="$HOME/minisql_run"
export LD_LIBRARY_PATH="$RUN_DIR:$LD_LIBRARY_PATH"

# 首次运行：复制二进制到 WSL 原生文件系统（避免 /mnt/c 上 disk_manager 极慢）
if [ ! -f "$RUN_DIR/disk_manager_test" ]; then
  echo ">>> 首次运行，复制测试程序到 $RUN_DIR ..."
  mkdir -p "$RUN_DIR"
  cp "$PROJECT/build/test/"{disk_manager_test,lru_replacer_test,clock_replacer_test,buffer_pool_manager_test,tuple_test,table_heap_test,b_plus_tree_test,index_iterator_test,catalog_test} "$RUN_DIR/"
  cp "$PROJECT/build/bin/libzSql.so" "$RUN_DIR/"
  chmod +x "$RUN_DIR"/*
  echo ">>> 复制完成"
fi

pause_for_screenshot() {
  local file="$1"
  local desc="$2"
  echo ""
  echo "╔══════════════════════════════════════════════════════════════╗"
  echo "║  请截图！保存为: screenshots/$file"
  echo "║  $desc"
  echo "╚══════════════════════════════════════════════════════════════╝"
  echo ""
  read -rp "截图完成后按 Enter 继续..."
  echo ""
}

cd "$RUN_DIR"

echo "============================================================"
echo "  实验一：磁盘与缓冲池管理"
echo "============================================================"
./disk_manager_test --gtest_color=yes
./lru_replacer_test --gtest_color=yes
./clock_replacer_test --gtest_color=yes
./buffer_pool_manager_test --gtest_color=yes
echo ">>> 实验一全部通过"
pause_for_screenshot "task1_test_result.png" "DiskManager / LRUReplacer / CLOCKReplacer / BufferPoolManager"

echo "============================================================"
echo "  实验二：记录管理"
echo "============================================================"
./tuple_test --gtest_color=yes
./table_heap_test --gtest_color=yes
echo ">>> 实验二全部通过"
pause_for_screenshot "task2_test_result.png" "TupleTest / TableHeapTest"

echo "============================================================"
echo "  实验三：B+树索引"
echo "============================================================"
./b_plus_tree_test --gtest_color=yes
./index_iterator_test --gtest_color=yes
echo ">>> 实验三全部通过"
pause_for_screenshot "task3_test_result.png" "BPlusTreeTest / IndexIteratorTest"

echo "============================================================"
echo "  实验四：目录管理"
echo "============================================================"
./catalog_test --gtest_color=yes
echo ">>> 实验四全部通过"
pause_for_screenshot "task4_test_result.png" "CatalogTest"

echo ""
echo "============================================================"
echo "  全部 4 个实验测试完成！"
echo "============================================================"
