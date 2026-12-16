@echo off

setlocal

set PROJECT=Build
set CONFIGURATION="Release"

:GETOPTS
if /I "%1" == "-p" set PROJECT=%2 & shift
if /I "%1" == "-d" set CONFIGURATION="debug"
shift
if not "%1" == "" goto GETOPTS

call msbuild /t:%PROJECT% /p:Configuration=%CONFIGURATION% /p:Platform="x64" /verbosity:minimal %ATHENA_ROOT%vs\athena.sln /m
