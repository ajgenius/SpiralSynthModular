AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm AnotherFilterTPT.h
plugindir = @PLUGINDIR@/dsp/AnotherFilterPlugin
plugin_LTLIBRARIES = AnotherFilterPlugin_DSP.la
AnotherFilterPlugin_DSP_la_SOURCES = AnotherFilterPlugin.h AnotherFilterPlugin.C
nodist_AnotherFilterPlugin_DSP_la_SOURCES = manifest.cpp
AnotherFilterPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
AnotherFilterPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/AnotherFilterPlugin_DSP.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/AnotherFilterPlugin_DSP.so"

include $(top_srcdir)/Plugins/Devices/manifest.am
