[README.md](https://github.com/user-attachments/files/35741519/README.md)
# NES Tetris (cc65)

An original NES falling-block puzzle game written in C for cc65. It uses
standard iNES Mapper 0 and can be opened in FCEUX.

## Build

With cc65 on `PATH`, run `build.bat`. The output is `tetris.nes`.

## Controls

- D-pad Left / Right: move
- D-pad Down: soft drop
- B: rotate
- A: hard drop
- Start: start / pause

## BUGS

- Why does the L-piece morph like that?
- However, we are leaving it as is on purpose because we want to examine the AI's output process and how it 'thinks.'

![tetris, cc65](https://github.com/kadokuratsuyoshi/AI_computing/blob/main/cc65/tetris/tetris.jpg)
![tetris, cc65](https://github.com/kadokuratsuyoshi/AI_computing/blob/main/cc65/tetris/tetris2.jpg)
