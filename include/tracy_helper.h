#ifndef TRACY_HELPER_H_INCLUDED
#define TRACY_HELPER_H_INCLUDED

#ifdef TRACY_ENABLE
#include "tracy/Tracy.hpp"
#define TRACY_ZONE ZoneScoped
#define TRACY_ZONE_N(name) ZoneScopedN(name)
#define TRACY_ZONE_C(color) ZoneScopedC(color)
#define TRACY_ZONE_NC(name, color) ZoneScopedNC(name, color)
#define TRACY_ZONE_TEXT(txt, size) ZoneText(txt, size)
#define TRACY_FRAME_MARK FrameMark
#define TRACY_FRAME_MARK_NAMED(name) FrameMarkNamed(name)
#define TRACY_PLOT(name, val) TracyPlot(name, val)
#define TRACY_SET_THREAD_NAME(name) tracy::SetThreadName(name)
#else
#define TRACY_ZONE ((void)0)
#define TRACY_ZONE_N(name) ((void)0)
#define TRACY_ZONE_C(color) ((void)0)
#define TRACY_ZONE_NC(name, color) ((void)0)
#define TRACY_ZONE_TEXT(txt, size) ((void)0)
#define TRACY_FRAME_MARK ((void)0)
#define TRACY_FRAME_MARK_NAMED(name) ((void)0)
#define TRACY_PLOT(name, val) ((void)0)
#define TRACY_SET_THREAD_NAME(name) ((void)0)
#endif

#endif // TRACY_HELPER_H_INCLUDED
