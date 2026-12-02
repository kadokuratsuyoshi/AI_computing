@echo off
setlocal
ca65 startup.asm -o startup.o
if errorlevel 1 exit /b 1
cl65 -t none -O -C tetris.cfg -o tetris.nes startup.o tetris.c
