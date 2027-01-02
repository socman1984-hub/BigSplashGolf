@echo off
rem The development game on California Golf Course, Cincinnati: the trial course mapped from its aerial photo and scorecard.
rem Settings (Saved_UnmappedTest) and course folders of its own: your game and courses aren't touched.
set T=%USERPROFILE%\Big Splash Golf unmapped test
start "" "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0..\..\unreal\OpenTeeGolf\OpenTeeGolf.uproject" -game -windowed -ResX=1600 -ResY=900 -noupdate -onlinebackup=off -saveddirsuffix=UnmappedTest "-coursesources=%T%\CourseSources" "-courses=%T%\Courses" "-modsdir=%T%\Mods" -course=California_Golf_Course %*
