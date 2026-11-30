@echo off
setlocal
title Instalar RUB3EQ - Windows x64
echo.
echo RUB3EQ 0.9.0 - Instalacion VST3 para Windows x64
echo Cierra FL Studio antes de continuar.
echo.
if not exist "%~dp0RUB3EQ.vst3\Contents\x86_64-win\RUB3EQ.vst3" (
  echo ERROR: Extrae todo el ZIP antes de ejecutar este instalador.
  pause
  exit /b 1
)
set "rub3eq_target=%CommonProgramFiles%\VST3\RUB3EQ.vst3"
set "rub3eq_backup=%LOCALAPPDATA%\RUB3NS\RUB3EQ\Backups\previous"
if exist "%rub3eq_target%" (
  echo Guardando copia de la version anterior...
  robocopy "%rub3eq_target%" "%rub3eq_backup%" /E /R:1 /W:1 /NFL /NDL /NJH /NJS >nul
  if errorlevel 8 (
    echo ERROR: No se pudo guardar la copia anterior. Instalacion detenida.
    pause
    exit /b 1
  )
)
echo Instalando en: %rub3eq_target%
robocopy "%~dp0RUB3EQ.vst3" "%rub3eq_target%" /E /R:1 /W:1 /NFL /NDL /NJH /NJS
if errorlevel 8 (
  echo.
  echo ERROR: Cierra FL Studio y ejecuta este archivo con clic derecho,
  echo "Ejecutar como administrador". Tambien puedes copiar manualmente
  echo la carpeta RUB3EQ.vst3 a C:\Program Files\Common Files\VST3\
  pause
  exit /b 1
)
echo.
echo Instalado. En FL Studio:
echo Options - Manage plugins - Verify plugins - Find installed plugins.
echo Anade RUB3EQ a un slot de efectos del Mixer.
pause
exit /b 0
