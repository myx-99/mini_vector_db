# MiniSQL 验收数据

本目录包含与官方「验收数据.zip」等价的本地生成文件。

## 文件说明

| 文件 | 说明 |
|------|------|
| `sql.txt` | 100000 条 `INSERT`，验收时用 `execfile "sql.txt"` 批量导入 |
| `account00.txt` ~ `account09.txt` | 每文件 10000 条，可分 10 次 `execfile` |
| `验收数据.zip` | 上述文件打包 |
| `balances.bin` | balance 浮点序列（供脚本再生成用） |
| `generate_acceptance_data.py` | 重新生成全部文件的脚本 |

## 验收时使用（在已 `use db0` 且建好 `account` 表之后）

```sql
execfile "docs/ZJUCSDB-MiniSQL/attachments/sql.txt";
-- 或分 10 次：
execfile "docs/ZJUCSDB-MiniSQL/attachments/account00.txt";
-- ... account09.txt
select * from account;  -- 应返回 100000 条
```

## 重新生成

```bash
python generate_acceptance_data.py
```

数据格式：`id = 12500000 + i`，`name = "name" + 五位数字`，`balance` 与官方参考数据一致。
