# #10 Q&A&BugFix

<code><font style="color:#E8323C;">RELEASE</font></code><font style="color:#E8323C;">模式下，</font><code><font style="color:#E8323C;">ASSERT</font></code><font style="color:#E8323C;">语句会被优化，从而不被执行。在小规模数据测试时，为了确保</font><code><font style="color:#E8323C;">ASSERT</font></code><font style="color:#E8323C;">能够被正常运行起到检测作用，请使用</font><code><font style="color:#E8323C;">DEBUG</font></code><font style="color:#E8323C;">模式进行。</font><code><font style="color:#E8323C;">RELEASE</font></code><font style="color:#E8323C;">模式下</font><code><font style="color:#E8323C;">DBStorageEngine</font></code><font style="color:#E8323C;">类的Bug修复详见：</font>[BugFix](https://git.zju.edu.cn/zjucsdb/minisql/-/merge_requests/3)<font style="color:#E8323C;">。该Bug会导致</font><code><font style="color:#E8323C;">DBStorageEngine</font></code><font style="color:#E8323C;">时预分配</font><code><font style="color:#E8323C;">CATALOG_META_PAGE</font></code><font style="color:#E8323C;">以及</font><code><font style="color:#E8323C;">INDEX_ROOTS_PAGE</font></code><font style="color:#E8323C;">这两个数据页的过程被跳过。</font>

相较于去年，minisql做出了如下更新：

1. 增加了Recovery Manager和Lock Manager两个模块
2. 修复了去年实验过程中发现的若干bug

## #10.0 START

1. 在编译时，碰到了包含`'march=native'`相关的错误时，只需在`CMakeList.txt`文件中搜索`'march=native'`，将其去掉即可。
2. 运行单个测试时，出现`IMPORTANCE NOTICE: This test program did not call testing::InitGoogleTest() before calling RUN_ALL_TESTS(). This is INVALID.`类似的错误，重新cmake一下，再编译单个测试文件应该就能够解决。如果仍未解决，目前可以暂时使用运行所有测试来代替。运行所有测试时，可以通过指定`Filter`（在`main_test.cpp`中注释的那行）来选择需要运行的测试用例。
3. 很多同学在用GDB调试时发现调试信息很少，大概率是没有用`DEBUG`模式。在执行`cmake`命令时，指定`-DBUILD_TYPE=Debug`再重新编译即可。
4. 编译时遇到如下类似错误，是因为环境中已经安装了GTest，与ThirdPart中的GTest产生冲突。如果将报错的GTestTargets.cmake文件暂时移走或删除还不能解决问题，有以下解法：
   1. 暂时移除anaconda的环境变量，或者删除anaconda里面的gtest
   2. 寻找debug生成文件里面的CMakeCache.txt，检查<font style="color:rgb(0, 0, 0);">里面和glog以及gflag相关的变量。如果</font>如下图所示，有变量仍然链接到anaconda里面的gflags，则在cmake的时候增加编译选项<code><font style="color:rgb(0, 0, 0);">-Dgflags_DIR=/opt/homebrew/lib/cmake/gflags</font></code><font style="color:rgb(0, 0, 0);">，其中路径替换成自己安装的gflags路径。</font>![1711010281092-51772079-8080-4a37-a566-cd5aca3ac669.png](./img/e5UhQyOhLGdefp5f/1711010281092-51772079-8080-4a37-a566-cd5aca3ac669-327326.png)![1716347436589-80e4d7a9-f0a5-469b-bcf8-2a0ebc1db6c4.png](./img/e5UhQyOhLGdefp5f/1716347436589-80e4d7a9-f0a5-469b-bcf8-2a0ebc1db6c4-774240.png)

## #10.3 INDEX

1. `BPlusTree::FindLeafPage`函数中，参数`page_id`的含义是什么？

> 是以page\_id的那一页为b+树的初始节点来找leafpage。如果page\_id == INVALID\_PAGE\_ID，那么从根节点开始查找。

2. `InternalPage::MoveAllTo`函数中，这个函数的意思是什么？参数`middle_key`的含义是什么？

> 这个函数是在合并的时候使用，把右节点合并到左节点。因为在右节点里，最左边value的key值是存在parent里的，所以要从parent获取。这个middle\_key即是最左边value的key值。

## #10.4 CATALOG

1. `IndexMetadata::Create`函数中，参数`key_map`和`CatalogManager::CreateIndex`函数中，参数`index_keys`的含义分别是？

> PS：善用全局搜索，用全局搜索一下这些变量在哪里被用到可以更好地帮助理解这个变量的作用。
>
> 对于前者，通过全局搜索引用，可以发现它在`Schema::ShallowCopySchema`中有被用到，且该函数的注释中给出了一个例子。实际上`key_map`可以简单地理解成，索引键分别位于元组中的哪几列（即它们在元组中的下标）。对于后者，表示创建索引时，哪几列（列名，字符串类型）是需要作为索引键的。

2. `TableMetadata`类中，`root_page_id_`指的是`TableHeap`的`root_page_id_`
3. `CatalogTableTest`中，`schema`采用`make_shared<Schema>`方式建立，发生了重复析构的问题，这是怎么回事呢？

> 这是因为CreateTable函数中，没有采用正确的方式拷贝schema。建议看一下DeepCopySchema和ShallowCopySchema函数，并选择正确的拷贝方式。

## #10.5 EXECUTOR

1. 对于`PRIMARY KEY`的列如何进行区分？

> 对于PK列，可以在表创建的时候，将PK列的信息写入`TableMetaData`中，此外，在`TableInfo`对象中，也可以增加有关PK列的属性，以在内存中维护PK信息。

2. 语法树可视化时，生成的`DOT`文件在哪里？

> 正常情况下，是在`build`或`build/bin`或者`build/test`下面，可以通过`find`命令查找。

3. 事务`Transaction`模块需要实现吗？

> 今年不需要实现，因为没有确定好事务的框架。但是明年估计就要了（所以说好好学，争取不重修）。

4. `ExecuteContext`这个类有什么用呢？

> 用于向上层传递一些信息，保留一些上下文的状态。但如果你在执行层直接打印结果的话，那么这个类其实就不太用得到，忽略即可。

5. `drop index`语句目前只给出了`index name`而没有给出`table name`（设计上的问题），这里可以通过不考虑重复`index name`的问题或是对所有`table`的`index`进行搜索来解决。
6. `create index`语句使用`using`时，`using`关键字的语法树结点在打印时会出现`error type`（缺少`using`关键字的语法树结点定义）。如果没有选做另外的索引类型，可以直接忽略这个问题。如果选做了另外的索引类型，那么可以暂且忽略`using`关键字的语法树结点的类型，在其子结点中获取索引类型。


> 更新: 2024-05-22 11:12:07  
> 原文: <https://www.yuque.com/yingchengjun/minisql/qwa3sh>