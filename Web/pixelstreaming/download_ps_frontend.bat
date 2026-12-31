@echo off
chcp 65001 >nul
echo ============================================================
echo  下载 Pixel Streaming 官方前端 (player.html)
echo  目标: UE 引擎 WebServers 目录
echo ============================================================
echo.
echo 404 原因: 信令服务器已启动，但未下载 Public\player.html
echo Epic 会返回 not_found.html
echo.
echo 请在「管理员/可写」权限下运行本脚本。
echo.

set "WS=D:\ProgramFiles\Epic Games\UE_5.3\Engine\Plugins\Media\PixelStreaming\Resources\WebServers"
cd /d "%WS%" || (
  echo 找不到目录: %WS%
  pause
  exit /b 1
)

echo [1/2] 删除过期 DOWNLOAD_VERSION 标记...
del /f /q DOWNLOAD_VERSION 2>nul

echo [2/2] 下载 UE5.3 分支源码 ^(需能访问 GitHub^)...
call get_ps_servers.bat /v 5.3

echo.
echo 注意: 分支包通常不含编译后的 Public\player.html
echo 若仍无 Public，请再执行 ^(需网络^):
echo   get_ps_servers.bat /r UE5.3-1.0.7
echo.
echo 或手动:
echo   1. 浏览器打开 https://github.com/EpicGames/PixelStreamingInfrastructure/releases
echo   2. 下载 UE5.3-1.0.7.zip
echo   3. 解压后把 SignallingWebServer\Public 拷到:
echo      %WS%\SignallingWebServer\Public
echo.
if exist "%WS%\SignallingWebServer\Public\player.html" (
  echo [OK] 已找到 player.html
) else (
  echo [缺少] SignallingWebServer\Public\player.html 仍不存在
)
echo.
echo 完成后: 在 UE 里重新「启动信令服务器」，浏览器打开 http://127.0.0.1/
pause
