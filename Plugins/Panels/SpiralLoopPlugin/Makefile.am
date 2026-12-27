AM_CPPFLAGS = $(SPIRALGUI_CFLAGS) $(SPIRALCORE_CFLAGS) -I$(top_srcdir) -I$(top_srcdir)/Plugins/Devices/SpiralLoopPlugin $(FLTK_CFLAGS) $(FLTK_CXXFLAGS)
plugindir = @PLUGINDIR@/panels/SpiralLoopPlugin
dist_plugin_DATA = info.json
plugin_LTLIBRARIES = SpiralLoopPlugin_GUI.la
SpiralLoopPlugin_GUI_la_SOURCES = SpiralLoopPluginGUI.cpp SpiralLoopPluginGUI.h
SpiralLoopPlugin_GUI_la_LDFLAGS = -module -avoid-version -shared -no-undefined
SpiralLoopPlugin_GUI_la_LIBADD = $(top_builddir)/GUI/Widgets/libSpiralWidgets.la $(top_builddir)/libs/libspiralcore/libspiralcore.la $(top_builddir)/GUI/Controls/libSpiralControls.la $(FLTK_LIBS) -lm
install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/SpiralLoopPlugin_GUI.la"
uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/SpiralLoopPlugin_GUI.so"
