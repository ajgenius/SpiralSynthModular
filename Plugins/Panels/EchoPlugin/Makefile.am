AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/EchoPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/EchoPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = EchoPlugin_GUI.la
EchoPlugin_GUI_la_SOURCES = EchoPluginGUI.cpp EchoPluginGUI.h
EchoPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
EchoPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/EchoPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/EchoPlugin_GUI.so"
