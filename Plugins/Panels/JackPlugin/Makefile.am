AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/JackPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/JackPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = JackPlugin_GUI.la
JackPlugin_GUI_la_SOURCES = JackPluginGUI.cpp JackPluginGUI.h
JackPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
JackPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/JackPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/JackPlugin_GUI.so"
