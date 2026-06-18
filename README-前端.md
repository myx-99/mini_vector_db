# Mini Vector DB 前端控制台

## 架构

- **引擎 + API**：Ubuntu VM（`~/minisql`）
- **浏览器 UI**：Windows（`frontend/`，Vite 开发服务器）

## 一、虚拟机（必须先做）

```bash
cd ~/minisql
git pull
cd build && cmake .. && make -j$(nproc)
./bin/main -q "show databases;"   # 应输出 Empty set，无 minisql >

# 启动 API（保持此终端不要关）
cd ~/minisql
bash backend/start-api.sh
```

**另开终端**测试（必须有 JSON 输出，若为空说明 API 没启动）：

```bash
curl http://127.0.0.1:8000/api/health
curl -X POST http://127.0.0.1:8000/api/sql/execute \
  -H "Content-Type: application/json" \
  -d '{"sql":"create database school;"}'
curl -X POST http://127.0.0.1:8000/api/sql/execute \
  -H "Content-Type: application/json" \
  -d '{"sql":"show databases;"}'
```

记下 VM IP：`hostname -I | awk '{print $1}'`

## 二、Windows 前端

```powershell
cd frontend
npm install
# 若 API 在 VM，编辑 .env.development：
# VITE_API_BASE=http://<VM_IP>:8000
npm run dev
```

浏览器打开 http://localhost:5173

**或使用 Vite 代理**（默认）：`vite.config.js` 将 `/api` 代理到 `127.0.0.1:8000` — 需在 Windows 上也能访问 VM 的 8000 端口（端口转发或 Host-Only 网络）。

### VMware 端口转发（可选）

将 VM 的 8000 映射到主机 8000，则 `.env.development` 保持 `VITE_API_BASE=` 空即可用代理。

## 三、演示 SQL

```sql
create database school;
use school;
create table users (id int, name char(32), age int, unique index idx_id (id));
insert into users values (1, 'Alice', 22);
insert into users values (2, 'Bob', 18);
select * from users where age > 20;   -- SeqScan，记下耗时
create index idx_age on users (age);
select * from users where age > 20;   -- IndexScan，对比耗时
```

## 四、新增引擎能力

- `main --batch` / `main -q "sql;"`：API 批处理，无语法树噪音
- 启动时自动加载 `./databases` 下已有库（跳过 `.heap`）
- 查询结束输出 `@@MINISQL plan=... ms=... rows=... lsn=...@@`

## 五、目录

```
backend/     FastAPI + 解析器
frontend/    Vue3 + Element Plus
scripts/     启动脚本
```
