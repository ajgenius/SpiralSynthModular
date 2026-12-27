AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/SmoothPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/SmoothPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = SmoothPlugin_GUI.la
SmoothPlugin_GUI_la_SOURCES = SmoothPluginGUI.cpp SmoothPluginGUI.h
SmoothPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
SmoothPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/SmoothPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/SmoothPlugin_GUI.so"
