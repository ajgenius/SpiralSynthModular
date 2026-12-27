AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/FlipflopPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/FlipflopPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = FlipflopPlugin_GUI.la
FlipflopPlugin_GUI_la_SOURCES = FlipflopPluginGUI.cpp FlipflopPluginGUI.h
FlipflopPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
FlipflopPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/FlipflopPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/FlipflopPlugin_GUI.so"
