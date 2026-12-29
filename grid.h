#ifndef GRID_H
#define GRID_H

#include <windows.h>

void Grid_RegisterClass(HINSTANCE hInst);
HWND Grid_Create(HWND parent, int x, int y, int w, int h, int id);
void Grid_SetSelected(HWND grid, int index);
int Grid_GetSelected(HWND grid);
void Grid_SetColorNames(HWND grid);

#endif
