@echo off
rem Runs build.py, and offers to install Python if there is none.
setlocal
set "PYTHONCHECK=import sys; sys.exit(sys.version_info < (3, 8))"

py -3 -c "%PYTHONCHECK%" >nul 2>&1
if not errorlevel 1 (
	py -3 "%~dp0build.py" %*
	goto end
)
rem Windows has a python.exe that only opens the Microsoft Store, so check that it works
python -c "%PYTHONCHECK%" >nul 2>&1
if not errorlevel 1 (
	python "%~dp0build.py" %*
	goto end
)

echo Building needs Python 3.8 or newer. This command installs it:
echo   winget install --id Python.Python.3.13 --exact
choice /m "Install it now"
if errorlevel 2 exit /b 1
winget install --id Python.Python.3.13 --exact
if errorlevel 1 exit /b 1
echo.
echo Python was installed. Open a new terminal, so that it can be found, and try again.
exit /b 1

:end
exit /b %errorlevel%
