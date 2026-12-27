AM_CPPFLAGS = -iquote$(top_srcdir)/libs/libspiralcore/Audio/include \
	-iquote$(top_srcdir)/libs/libspiralcore/Plugin/include \
	-iquote$(top_srcdir)/libs/libspiralcore/File/include \
	-iquote$(top_srcdir)/libs/libspiralcore/include -I$(top_builddir)

plugindir = @PLUGINDIR@/audio/WASAPI
plugin_LTLIBRARIES = WASAPI_Audio.la
WASAPI_Audio_la_SOURCES = WASAPIClient.h WASAPIClient.cpp Module.cpp
WASAPI_Audio_la_LDFLAGS = -module -avoid-version -shared -no-undefined
WASAPI_Audio_la_LIBADD = $(top_builddir)/libs/libspiralcore/libspiralcore.la $(WASAPI_LIBS)

install-data-hook:
	-rm -f "$(DESTDIR)$(plugindir)/WASAPI_Audio.la"

uninstall-local:
	rm -f "$(DESTDIR)$(plugindir)/WASAPI_Audio@plugin_module_ext@"
