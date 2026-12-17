@echo off
python -B "%~dp0build_vd.py" %*
exit /b %errorlevel%
