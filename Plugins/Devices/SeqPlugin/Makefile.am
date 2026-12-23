AM_CPPFLAGS = $(FLTK_CXXFLAGS) -I$(top_srcdir)/GUI/Controls $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/SeqPlugin
plugin_LTLIBRARIES = SeqPlugin_DSP.la
SeqPlugin_DSP_la_SOURCES = SeqPlugin.h PatternSource.h SeqPlugin.C
nodist_SeqPlugin_DSP_la_SOURCES = manifest.cpp
SeqPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
SeqPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
