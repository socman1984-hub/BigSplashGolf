@echo off
rem The development game with no courses yet, to try "Map it with Claude": open Course builder, find a course that has
rem no holes on the map (California Golf Course Cincinnati is one), and press See what's mapped there.
rem Settings (Saved_MapTry) and course folders of its own: your game and courses aren't touched.
set T=%USERPROFILE%\Big Splash Golf map test
if not exist "%T%\CourseSources" mkdir "%T%\CourseSources"
if not exist "%T%\Courses" mkdir "%T%\Courses"
if not exist "%T%\Mods" mkdir "%T%\Mods"
start "" "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0..\..\unreal\OpenTeeGolf\OpenTeeGolf.uproject" -game -windowed -ResX=1600 -ResY=900 -noupdate -onlinebackup=off -saveddirsuffix=MapTry "-coursesources=%T%\CourseSources" "-courses=%T%\Courses" "-modsdir=%T%\Mods" %*
