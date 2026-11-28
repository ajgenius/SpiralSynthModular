AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir)
EXTRA_DIST = SpiralIcon.xpm
plugindir = @PLUGINDIR@/dsp/VAFilterPlugin
plugin_LTLIBRARIES = VAFilterPlugin_DSP.la
VAFilterPlugin_DSP_la_SOURCES = VAFilterCore.h VAFilterPlugin.h VAFilterPlugin.C
nodist_VAFilterPlugin_DSP_la_SOURCES = manifest.cpp
VAFilterPlugin_DSP_la_LDFLAGS = -module -avoid-version -shared -no-undefined
VAFilterPlugin_DSP_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/VAFilterPlugin_DSP.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/VAFilterPlugin_DSP.so"

include $(top_srcdir)/Plugins/Devices/manifest.am
EXTRA_DIST = SpiralIcon.xpm info.json
include $(top_srcdir)/Plugins/GUI/builtin-panel.am
