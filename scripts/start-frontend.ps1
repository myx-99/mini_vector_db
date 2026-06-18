# Windows: 启动前端开发服务器（用 npm.cmd 绕过 PowerShell 脚本策略）
Set-Location "$PSScriptRoot\..\frontend"
if (-not (Test-Path node_modules)) { npm.cmd install }
npm.cmd run dev
