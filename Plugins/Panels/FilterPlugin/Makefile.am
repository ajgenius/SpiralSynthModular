AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/FilterPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/FilterPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = FilterPlugin_GUI.la
FilterPlugin_GUI_la_SOURCES = FilterPluginGUI.cpp FilterPluginGUI.h
FilterPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
FilterPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/FilterPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/FilterPlugin_GUI.so"
