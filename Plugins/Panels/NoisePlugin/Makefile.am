AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/NoisePlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/NoisePlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = NoisePlugin_GUI.la
NoisePlugin_GUI_la_SOURCES = NoisePluginGUI.cpp NoisePluginGUI.h
NoisePlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
NoisePlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/NoisePlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/NoisePlugin_GUI.so"
