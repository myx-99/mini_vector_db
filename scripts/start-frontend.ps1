# Windows: 启动前端开发服务器
Set-Location "$PSScriptRoot\..\frontend"
if (-not (Test-Path node_modules)) { npm install }
npm run dev
