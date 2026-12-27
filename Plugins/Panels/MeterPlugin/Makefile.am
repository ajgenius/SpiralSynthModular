AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/MeterPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/MeterPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = MeterPlugin_GUI.la
MeterPlugin_GUI_la_SOURCES = MeterPluginGUI.cpp MeterPluginGUI.h
MeterPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
MeterPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/MeterPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/MeterPlugin_GUI.so"
