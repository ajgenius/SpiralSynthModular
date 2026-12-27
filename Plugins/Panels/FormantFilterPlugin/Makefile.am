AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/FormantFilterPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/FormantFilterPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = FormantFilterPlugin_GUI.la
FormantFilterPlugin_GUI_la_SOURCES = FormantFilterPluginGUI.cpp FormantFilterPluginGUI.h
FormantFilterPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
FormantFilterPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/FormantFilterPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/FormantFilterPlugin_GUI.so"
