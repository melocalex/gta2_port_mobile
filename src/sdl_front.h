// SDL 1.2 front end: window/framebuffer, event pump, scripted input, screenshots (original code for this port).
#pragma once
#include "rast.h"

// The framebuffer the rasteriser draws into (internal resolution) and the scale from the game's 640x480 space.
const RastTarget* Port_Target();
float Port_ScaleX();
float Port_ScaleY();
