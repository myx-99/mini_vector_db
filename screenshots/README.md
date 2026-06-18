# 测试截图占位

运行以下命令获取测试截图后，将图片放置于此目录：

```bash
cd build

# 实验一：磁盘与缓冲池管理
ctest -R DiskManagerTest -R LRUReplacerTest -R CLOCKReplacerTest -R BufferPoolManagerTest --output-on-failure

# 实验二：记录管理
ctest -R TupleTest -R TableHeapTest --output-on-failure

# 实验三：B+树索引
ctest -R BPlusTreeTests -R IndexIteratorTest --output-on-failure

# 实验四：目录管理
ctest -R CatalogTest --output-on-failure

# 或者一键运行全部
ctest --output-on-failure
```

| 截图文件 | 说明 |
|----------|------|
| `task1_test_result.png` | 实验一：DiskManager / LRUReplacer / CLOCKReplacer / BufferPoolManager 全部通过 |
| `task2_test_result.png` | 实验二：Field 序列化 / Row 读写 / TableHeap 批量 10000 条 全部通过 |
| `task3_test_result.png` | 实验三：B+Tree 2000 插入-删除 / IndexIterator / KeyManager 全部通过 |
| `task4_test_result.png` | 实验四：CatalogMeta 序列化 / 表创建与恢复 / 索引恢复 全部通过 |
