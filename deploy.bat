@echo off
cd /d "%~dp0"
echo Needs Node.js from https://nodejs.org
call npx wrangler@4 login
call npx wrangler@4 deploy
echo.
echo Copy the https://...workers.dev address above into server.txt next to Blocks3D.exe
pause
