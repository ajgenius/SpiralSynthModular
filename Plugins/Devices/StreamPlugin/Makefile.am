AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/StreamPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = StreamPlugin_DSP.la
StreamPlugin_DSP_la_SOURCES = StreamPlugin.h StreamPlugin.C
StreamPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
StreamPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm

include $(top_srcdir)/Plugins/module.am
