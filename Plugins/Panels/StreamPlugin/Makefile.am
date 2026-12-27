AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/StreamPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/StreamPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = StreamPlugin_GUI.la
StreamPlugin_GUI_la_SOURCES = StreamPluginGUI.cpp StreamPluginGUI.h
StreamPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
StreamPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/StreamPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/StreamPlugin_GUI.so"
