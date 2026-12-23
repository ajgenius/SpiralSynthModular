AM_CPPFLAGS = $(FLTK_CXXFLAGS) -I$(top_srcdir)/GUI/Controls $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/SequencerPlugin
plugin_LTLIBRARIES = SequencerPlugin_DSP.la
SequencerPlugin_DSP_la_SOURCES = SequencerPlugin.h PatternSource.h SequencerPlugin.C
nodist_SequencerPlugin_DSP_la_SOURCES = manifest.cpp
SequencerPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
SequencerPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/Devices/manifest.am
include $(top_srcdir)/Plugins/module.am
