@echo off
setlocal
cd /d "%~dp0"
echo [1/2] Bien dich...
call build.bat > build_log.txt 2>&1
if errorlevel 1 (
    type build_log.txt
    echo [LOI] Bien dich that bai, xem build_log.txt
    pause
    exit /b 1
)
echo [2/2] Chay kiem thu, khoang 1 phut...
set PY=
py -3 -c "import sys" >nul 2>&1 && set PY=py -3
if not defined PY python -c "import sys" >nul 2>&1 && set PY=python
if not defined PY (
    echo [LOI] Chua cai Python 3. Tai tai https://www.python.org/downloads/
    echo KHONG CO PYTHON > ket_qua_kiem_thu.txt
    pause
    exit /b 1
)
%PY% kiem_thu.py
pause
endlocal
