#pragma once
// Emscripten (WebGL 2) shim for glad. The web build uses the browser's GLES 3.0 / WebGL 2 headers
// instead of the desktop GL loader, so includes of <glad/glad.h> keep working unchanged.
#include <GLES3/gl3.h>
