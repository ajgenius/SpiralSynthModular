AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/FlipflopPlugin
plugin_LTLIBRARIES = FlipflopPlugin_DSP.la
FlipflopPlugin_DSP_la_SOURCES = FlipflopPlugin.h FlipflopPlugin.C
nodist_FlipflopPlugin_DSP_la_SOURCES = manifest.cpp
FlipflopPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
FlipflopPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
