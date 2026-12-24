// Compatibility include: the implementation lives in gfx_metal.c so the main binary
// does not eagerly link AppKit/QuartzCore/Metal. Tools that compile this file directly
// with -framework flags still work.
#include "gfx_metal.c"
