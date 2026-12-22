AM_CPPFLAGS = $(FLTK_CXXFLAGS) -I$(top_srcdir)/GUI/Controls $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/SeqPlugin
plugin_LTLIBRARIES = SeqPlugin_DSP.la
SeqPlugin_DSP_la_SOURCES = SeqPlugin.h PatternSource.h SeqPlugin.C
dist_plugin_DATA = info.json
SeqPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
SeqPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/SeqPlugin_DSP.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/SeqPlugin_DSP.so"
