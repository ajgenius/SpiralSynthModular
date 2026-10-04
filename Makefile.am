AUTOMAKE_OPTIONS = foreign
SUBDIRS = JSON libs/libSpumoni libspiralcore GUI Plugins

AM_CPPFLAGS =                                              \
                $(FLTK_CXXFLAGS)                        \
                $(SPIRALGUI_CFLAGS)           \
                $(SPIRALCORE_CFLAGS)                    \
                -I$(top_srcdir)/libs/libSpumoni/include \
                -I$(top_srcdir)/libSSMCore/include
if HAVE_YAJL
# The file contract: the host hands each device its own state under it.
AM_CPPFLAGS += -DHAVE_YAJL -I$(top_srcdir)/JSON $(YAJL_CFLAGS) -DSPIRALCORE_SCHEMA_DIR='"$(abs_top_srcdir)/libspiralcore/File/schemas"'
endif

SpiralSynthModular_LDADD = 							\
	$(FLTK_LIBS) $(MIDI_LIBS)					\
	-lm				\
	$(top_builddir)/GUI/Widgets/libSpiralWidgets.la \
                $(top_builddir)/libspiralcore/libspiralcore.la


EXTRA_DIST = autogen.sh build-aux/macos-bundle.sh GUI/SpiralSynthModular.icns Examples
EXTRA_DIST += tools/native-audio/README.md tools/native-audio/build-macos.sh \
	tools/native-audio/patches/jack2-coreaudio-latency.patch \
	tools/native-audio/patches/portaudio-coreaudio-latency.patch
SpiralPlugins = $(libdir)/SpiralPlugins

bin_PROGRAMS = SpiralSynthModular
SpiralSynthModular_SOURCES = MacBundle.h \
		SpiralSynthPluginLocation.h \
		SpiralInfo.h		\
		SpiralInfo.C		\
		SpiralSynthModular.h \
		SpiralSynthModular.C \
		libSSMCore/include/PatchProject.h \
		libSSMCore/src/PatchProject.cpp \
		SettingsWindow.h \
		SettingsWindow.C \
		UnavailablePlugin.h \
		UnavailablePlugin.C \
		main.cpp

AM_CPPFLAGS += -DPLUGIN_PATH_LOCATION=\"$(ssm_plugindir)/\"
AM_CPPFLAGS += -DSSM_EXAMPLES_DIR=\"$(pkgdatadir)/Examples\"
ssm_plugindir = @PLUGINDIR@

# Widgets and loadable plugins resolve host symbols from the executable.
SpiralSynthModular_LDFLAGS = -export-dynamic

BUNDLE_DIR = $(abs_builddir)/SpiralSynthModular.app
.PHONY: bundle
if MACOS_BUNDLE
bundle: all
	+$(SHELL) "$(srcdir)/build-aux/macos-bundle.sh" "$(MAKE)" \
		"$(bindir)" "$(libdir)" "$(ssm_plugindir)" \
		"$(srcdir)" "$(PACKAGE_VERSION)" "$(BUNDLE_DIR)"
else
bundle:
	@echo "Bundle packaging requires macOS"; exit 1
endif

# Example patches, including the sampler's sibling folder of waves.
install-data-local:
	$(MKDIR_P) "$(DESTDIR)$(pkgdatadir)/Examples"
	cp -R "$(srcdir)/Examples/." "$(DESTDIR)$(pkgdatadir)/Examples"

uninstall-local:
	rm -rf "$(DESTDIR)$(pkgdatadir)/Examples"
