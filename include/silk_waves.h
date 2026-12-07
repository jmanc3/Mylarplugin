#pragma once

#include <GLES3/gl32.h>

namespace silk_waves {

// Pick a fresh random color palette and reset simulation state for all monitors.
// Does not require an active GL context; textures/buffers are cleared on next render.
void reset();

// Render one frame of Silk Waves at full resolution (width x height) into `output_tex`
// (which must be a GL_TEXTURE_2D allocated with GL_RGBA8 at width x height).
// Saves and restores all modified OpenGL state.
// Returns true on success, false if GL/FBO setup failed (caller may fall back).
bool render_to_texture(int monitor_id, GLuint output_tex, int width, int height,
                       float glitter_amount, bool show_wave_spline);

// Delete all GL programs, VAOs, FBOs, and per-monitor textures.
// Requires an active EGL/GL context.
void cleanup_gl();

} // namespace silk_waves
