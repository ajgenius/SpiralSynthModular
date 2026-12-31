dnl Library Revisions

m4_define([lt_current], [0])
m4_define([lt_revision], [1])
m4_define([lt_age], [0])
          
dnl Process this file with autoconf to produce a configure script.
AC_INIT([SpiralSynthModular], [0.3.4])
AC_CONFIG_SRCDIR([SpiralSynthModular.C])

AC_DEFINE([SSM_HOST_ABI], ["ssm-fltk-audio-8"], [SSM plugin host ABI])

AM_INIT_AUTOMAKE

dnl Generate the configuration header.
AC_CONFIG_HEADERS([config.h])

dnl Initialize maintainer mode
AM_MAINTAINER_MODE

dnl Checks for programs.
AC_PROG_CC
AC_PROG_CXX
AC_C_BIGENDIAN
AC_PROG_INSTALL

AM_PROG_LIBTOOL

AC_PATH_TOOL([PKG_CONFIG], [pkg-config], [no])


dnl ---- Optional loadable audio backends ----

AC_ARG_ENABLE([portaudio],
    [AS_HELP_STRING([--disable-portaudio], [Do not build PortAudio output support])],
    [enable_output_portaudio="$enableval"], [enable_output_portaudio="yes"])
have_output_portaudio="no"
portaudio_message="manually disabled"
PORTAUDIO_CFLAGS=""
PORTAUDIO_LIBS=""
if test "x$enable_output_portaudio" = "xyes"; then
    if test "$PKG_CONFIG" != no && $PKG_CONFIG --exists portaudio-2.0; then
        PORTAUDIO_CFLAGS=`$PKG_CONFIG --cflags portaudio-2.0`
        PORTAUDIO_LIBS=`$PKG_CONFIG --libs portaudio-2.0`
        have_output_portaudio=yes
        portaudio_message=found
    fi
    if test "x$have_output_portaudio" != "xyes"; then
        AC_CHECK_HEADER([portaudio.h],
            [save_LIBS="$LIBS"
             AC_CHECK_LIB([portaudio], [Pa_WriteStream],
                [have_output_portaudio="yes"; PORTAUDIO_LIBS="-lportaudio"; portaudio_message="found"],
                [portaudio_message="libportaudio not found"])
             LIBS="$save_LIBS"],
            [portaudio_message="portaudio.h not found"])
    fi
fi
if test "x$have_output_portaudio" = "xyes"; then
    AC_DEFINE([HAVE_OUTPUT_PORTAUDIO], [1], [Build PortAudio audio backend module])
fi
AC_SUBST([PORTAUDIO_CFLAGS])
AC_SUBST([PORTAUDIO_LIBS])
AM_CONDITIONAL([HAVE_OUTPUT_PORTAUDIO], [test "x$have_output_portaudio" = "xyes"])

AC_ARG_ENABLE([alsa-output],
    [AS_HELP_STRING([--disable-alsa-output], [Do not build ALSA PCM output support])],
    [enable_output_alsa="$enableval"], [enable_output_alsa="yes"])
have_output_alsa="no"
alsa_output_message="manually disabled"
ALSA_CFLAGS=""
ALSA_LIBS=""
if test "x$enable_output_alsa" = "xyes"; then
    if test "$PKG_CONFIG" != no && $PKG_CONFIG --exists alsa; then
        ALSA_CFLAGS=`$PKG_CONFIG --cflags alsa`
        ALSA_LIBS=`$PKG_CONFIG --libs alsa`
        have_output_alsa=yes
        alsa_output_message=found
    fi
    if test "x$have_output_alsa" != "xyes"; then
        AC_CHECK_HEADER([alsa/asoundlib.h],
            [save_LIBS="$LIBS"
             AC_CHECK_LIB([asound], [snd_pcm_open],
                [have_output_alsa="yes"; ALSA_LIBS="-lasound"; alsa_output_message="found"],
                [alsa_output_message="libasound not found"])
             LIBS="$save_LIBS"],
            [alsa_output_message="alsa/asoundlib.h not found"])
    fi
fi
if test "x$have_output_alsa" = "xyes"; then
    AC_DEFINE([HAVE_OUTPUT_ALSA], [1], [Build ALSA PCM audio backend module])

    save_CPPFLAGS="$CPPFLAGS"
    save_LIBS="$LIBS"
    CPPFLAGS="$CPPFLAGS $ALSA_CFLAGS"
    LIBS="$ALSA_LIBS $LIBS"
    AC_MSG_CHECKING([for monotonic ALSA PCM timestamps])
    AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <alsa/asoundlib.h>]], [[
        return snd_pcm_sw_params_set_tstamp_type(0, 0, SND_PCM_TSTAMP_TYPE_MONOTONIC);
    ]])], [
        AC_DEFINE([HAVE_ALSA_MONOTONIC_TIMESTAMP], [1], [ALSA supports monotonic PCM timestamps])
        AC_MSG_RESULT([yes])
    ], [AC_MSG_RESULT([no])])
    CPPFLAGS="$save_CPPFLAGS"
    LIBS="$save_LIBS"
fi
AC_SUBST([ALSA_CFLAGS])
AC_SUBST([ALSA_LIBS])
AM_CONDITIONAL([HAVE_OUTPUT_ALSA], [test "x$have_output_alsa" = "xyes"])

AC_ARG_ENABLE([oss-output],
    [AS_HELP_STRING([--disable-oss-output], [Do not build legacy OSS output support])],
    [enable_output_oss="$enableval"], [enable_output_oss="yes"])
have_output_oss="no"
oss_output_message="manually disabled"
case "$host_os" in
    openbsd*) dnl its soundcard.h only covers the mixer
        enable_output_oss="no"
        oss_output_message="OpenBSD plays through sndio"
        ;;
esac
if test "x$enable_output_oss" = "xyes"; then
    AC_CHECK_HEADERS([sys/soundcard.h soundcard.h machine/soundcard.h])
    if test "x$ac_cv_header_sys_soundcard_h" = "xyes" -o \
            "x$ac_cv_header_soundcard_h" = "xyes" -o \
            "x$ac_cv_header_machine_soundcard_h" = "xyes"; then
        have_output_oss="yes"
        oss_output_message="found"
    else
        oss_output_message="no OSS soundcard header found"
    fi
fi
if test "x$have_output_oss" = "xyes"; then
    AC_DEFINE([HAVE_OUTPUT_OSS], [1], [Build OSS audio backend module])
fi
AM_CONDITIONAL([HAVE_OUTPUT_OSS], [test "x$have_output_oss" = "xyes"])

AC_ARG_ENABLE([sndio],
    [AS_HELP_STRING([--disable-sndio], [Do not build sndio output support])],
    [enable_output_sndio="$enableval"], [enable_output_sndio="yes"])
have_output_sndio="no"
sndio_message="manually disabled"
SNDIO_LIBS=""
if test "x$enable_output_sndio" = "xyes"; then
    AC_CHECK_HEADER([sndio.h],
        [AC_CHECK_LIB([sndio], [sio_open],
            [have_output_sndio="yes"; SNDIO_LIBS="-lsndio"; sndio_message="found"],
            [sndio_message="libsndio not found"])],
        [sndio_message="sndio.h not found"])
fi
AC_SUBST([SNDIO_LIBS])
AM_CONDITIONAL([HAVE_OUTPUT_SNDIO], [test "x$have_output_sndio" = "xyes"])

AC_ARG_ENABLE([wasapi],
    [AS_HELP_STRING([--disable-wasapi], [Do not build the native Windows WASAPI output module])],
    [enable_wasapi="$enableval"], [enable_wasapi=auto])
have_wasapi=no
WASAPI_LIBS=""
if test "$enable_wasapi" != no; then
    wasapi_saved_LIBS="$LIBS"
    LIBS="$LIBS -lole32 -luuid"
    AC_LANG_PUSH([C++])
    AC_LINK_IFELSE([AC_LANG_PROGRAM([[
        #ifndef _WIN32
        #error WASAPI requires Windows
        #endif
        #include <windows.h>
        #include <mmdeviceapi.h>
        #include <mmreg.h>
        #include <audioclient.h>
    ]], [[
        IAudioClient *client = 0;
        IMMDeviceEnumerator *devices = 0;
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK
            | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        (void)client; (void)flags;
        CoCreateInstance(__uuidof(MMDeviceEnumerator), 0, CLSCTX_ALL,
            __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(&devices));
        if (devices) devices->Release();
    ]])], [have_wasapi=yes], [])
    AC_LANG_POP([C++])
    LIBS="$wasapi_saved_LIBS"
fi
if test "$have_wasapi" = yes; then
    dnl MinGW has only a static libuuid. Named as a library it makes libtool
    dnl build a static archive and no DLL, so it goes straight to the linker.
    WASAPI_LIBS="-lole32 -Wl,-luuid"
elif test "$enable_wasapi" = yes; then
    AC_MSG_ERROR([WASAPI requested but the Windows SDK headers and libraries are unavailable])
fi
AC_SUBST([WASAPI_LIBS])
AM_CONDITIONAL([HAVE_WASAPI], [test "$have_wasapi" = yes])
AC_MSG_NOTICE([Native WASAPI output: $have_wasapi])

dnl Native CoreAudio is optional; other platforms keep their existing clients.
AC_ARG_ENABLE([coreaudio],
    [AS_HELP_STRING([--disable-coreaudio], [Do not build the native CoreAudio client])],
    [enable_coreaudio="$enableval"], [enable_coreaudio="auto"])
have_coreaudio=no
CORE_AUDIO_LIBS=""
if test "x$enable_coreaudio" != "xno"; then
    ssm_saved_LIBS="$LIBS"
    LIBS="$LIBS -framework AudioUnit -framework CoreAudio -framework CoreFoundation"
    AC_LANG_PUSH([C++])
    AC_LINK_IFELSE([AC_LANG_PROGRAM([[
        #include <AudioUnit/AudioUnit.h>
        #include <CoreAudio/CoreAudio.h>
    ]], [[
        AudioComponentDescription description = {};
        AudioComponent component = AudioComponentFindNext(0, &description);
        AudioUnit unit = 0;
        AudioComponentInstanceNew(component, &unit);
        AudioObjectPropertyAddress address = {};
        UInt32 size = 0;
        AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, 0, &size, 0);
    ]])], [have_coreaudio=yes], [])
    AC_LANG_POP([C++])
    LIBS="$ssm_saved_LIBS"
fi
if test "$have_coreaudio" = yes; then
    CORE_AUDIO_LIBS="-framework AudioUnit -framework CoreAudio -framework CoreFoundation"
    AC_DEFINE([HAVE_CORE_AUDIO_CLIENT], [1], [Build the native CoreAudio client])
elif test "$enable_coreaudio" = yes; then
    AC_MSG_ERROR([CoreAudio requested but its headers and frameworks are unavailable])
fi
AC_SUBST([CORE_AUDIO_LIBS])
AM_CONDITIONAL([HAVE_CORE_AUDIO_CLIENT], [test "$have_coreaudio" = yes])
AC_MSG_NOTICE([Native CoreAudio client: $have_coreaudio])

dnl Where consumers find libspiralcore's headers. Groups inside the library
dnl add their include directory here, nowhere else.
SPIRALCORE_CFLAGS='-I$(top_srcdir)/libs/libspiralcore/include -I$(top_srcdir)/libs/libspiralcore/File/include -I$(top_srcdir)/libs/libspiralcore/Plugin/include -I$(top_srcdir)/libs/libspiralcore/Audio/include -I$(top_srcdir)/libs/libspiralcore/Midi/include'
AC_SUBST([SPIRALCORE_CFLAGS])

dnl Where editors and the host find the toolkit-side headers; groups under
dnl GUI/ add their directory here, nowhere else.
SPIRALGUI_CFLAGS='-I$(top_srcdir)/GUI/Widgets -I$(top_srcdir)/GUI/Controls'
AC_SUBST([SPIRALGUI_CFLAGS])

AC_ARG_ENABLE([pipewire],
    AS_HELP_STRING([--disable-pipewire], [Do not build the optional C++11 PipeWire audio module]),
    [enable_output_pipewire="$enableval"], [enable_output_pipewire="yes"])
have_output_pipewire="no"
pipewire_message="manually disabled"
if test "x$enable_output_pipewire" = "xyes"; then
    PKG_CHECK_MODULES([PIPEWIRE], [libpipewire-0.3 >= 0.3.50], [
        ssm_saved_CPPFLAGS="$CPPFLAGS"
        ssm_saved_LIBS="$LIBS"
        CPPFLAGS="$CPPFLAGS $PIPEWIRE_CFLAGS"
        LIBS="$PIPEWIRE_LIBS $LIBS"
        AC_LANG_PUSH([C++])
        AC_LINK_IFELSE([AC_LANG_PROGRAM([[
            #include <atomic>
            #include <pipewire/pipewire.h>
        ]], [[
            std::atomic<unsigned> frames(0);
            struct pw_time timing;
            pw_init(0, 0);
            (void)frames.load();
            pw_stream_get_time_n(0, &timing, sizeof(timing));
        ]])], [have_output_pipewire="yes"; pipewire_message="found"],
            [pipewire_message="C++11 headers or native symbols unavailable"])
        AC_LANG_POP([C++])
        CPPFLAGS="$ssm_saved_CPPFLAGS"
        LIBS="$ssm_saved_LIBS"
    ], [pipewire_message="libpipewire-0.3 >= 0.3.50 not found"])
fi
if test "x$have_output_pipewire" = "xyes"; then
    AC_DEFINE([HAVE_OUTPUT_PIPEWIRE], [1], [Build the PipeWire audio module])
fi
AM_CONDITIONAL([HAVE_OUTPUT_PIPEWIRE], [test "x$have_output_pipewire" = "xyes"])
AC_MSG_NOTICE([PipeWire audio module: $pipewire_message])

AC_ARG_ENABLE([esd],
    AS_HELP_STRING([--disable-esd], [Do not build the ESD compatibility audio module]),
    [enable_output_esd="$enableval"], [enable_output_esd="yes"])
have_output_esd="no"
if test "x$enable_output_esd" = "xyes"; then
    PKG_CHECK_MODULES([ESOUND], [esound], [have_output_esd="yes"], [have_output_esd="no"])
fi
if test "x$have_output_esd" = "xyes"; then
    AC_DEFINE([HAVE_OUTPUT_ESD], [1], [Build the ESD compatibility audio module])
fi
AM_CONDITIONAL([HAVE_OUTPUT_ESD], [test "x$have_output_esd" = "xyes"])
AC_MSG_NOTICE([ESD compatibility module: $have_output_esd])

dnl MIDI APIs are linked only by their loadable backend. Each check is
dnl pkg-config first, then the header and library the way the audio
dnl modules find them.
AC_ARG_ENABLE([rtmidi], AS_HELP_STRING([--disable-rtmidi], [Do not build the RtMidi MIDI backend]), [], [enable_rtmidi=yes])
have_rtmidi=no
RTMIDI_CFLAGS=""
RTMIDI_CXXFLAGS=""
RTMIDI_LIBS=""
if test "x$enable_rtmidi" != xno; then
  AC_LANG_PUSH([C++])
  ssm_saved_CXXFLAGS="$CXXFLAGS"
  case " $CXX $CPPFLAGS $CXXFLAGS " in
    *" -std="*|*" --std="*|*" -ansi "*) ;;
    *)
      AC_COMPILE_IFELSE([AC_LANG_PROGRAM([[
        #if __cplusplus < 201103L
        #error RtMidi needs C++11
        #endif
      ]])], [], [RTMIDI_CXXFLAGS="-std=c++11"])
      ;;
  esac
  CXXFLAGS="$RTMIDI_CXXFLAGS $CXXFLAGS"
  PKG_CHECK_MODULES([RTMIDI], [rtmidi >= 4.0], [have_rtmidi=yes],
    [AC_CHECK_HEADER([rtmidi/RtMidi.h],
      [AC_CHECK_LIB([rtmidi], [main], [have_rtmidi=yes; RTMIDI_LIBS="-lrtmidi"
         AC_DEFINE([HAVE_RTMIDI_SUBDIR_HEADER], [1], [RtMidi.h lives under rtmidi/])])])])
  if test "x$have_rtmidi" = xyes; then
    ssm_saved_CPPFLAGS="$CPPFLAGS"
    ssm_saved_LIBS="$LIBS"
    CPPFLAGS="$CPPFLAGS $RTMIDI_CFLAGS"
    LIBS="$RTMIDI_LIBS -lpthread $LIBS"
    AC_LINK_IFELSE([AC_LANG_PROGRAM([[
      #if __cplusplus < 201103L
      #error RtMidi needs C++11
      #endif
      #include <atomic>
      #include <thread>
      #ifdef HAVE_RTMIDI_SUBDIR_HEADER
      #include <rtmidi/RtMidi.h>
      #else
      #include <RtMidi.h>
      #endif
    ]], [[
      std::atomic<bool> stop(false);
      std::thread worker;
      RtMidiIn input;
      return stop.load() || worker.joinable() || input.getPortCount();
    ]])], [], [have_rtmidi=no])
    CPPFLAGS="$ssm_saved_CPPFLAGS"
    LIBS="$ssm_saved_LIBS"
  fi
  CXXFLAGS="$ssm_saved_CXXFLAGS"
  AC_LANG_POP([C++])
fi
AC_SUBST([RTMIDI_CFLAGS])
AC_SUBST([RTMIDI_CXXFLAGS])
AC_SUBST([RTMIDI_LIBS])
AM_CONDITIONAL([HAVE_RTMIDI], [test "x$have_rtmidi" = xyes])
AC_MSG_NOTICE([RtMidi MIDI module: $have_rtmidi])

AC_ARG_ENABLE([alsa-midi], AS_HELP_STRING([--disable-alsa-midi], [Do not build native ALSA sequencer MIDI]), [], [enable_alsa_midi=yes])
have_alsa_midi=no
ALSA_MIDI_CFLAGS=""
ALSA_MIDI_LIBS=""
if test "x$enable_alsa_midi" != xno; then
  PKG_CHECK_MODULES([ALSA_MIDI], [alsa], [have_alsa_midi=yes],
    [AC_CHECK_HEADER([alsa/asoundlib.h],
      [AC_CHECK_LIB([asound], [snd_seq_open], [have_alsa_midi=yes; ALSA_MIDI_LIBS="-lasound"])])])
fi
AC_SUBST([ALSA_MIDI_CFLAGS])
AC_SUBST([ALSA_MIDI_LIBS])
AM_CONDITIONAL([HAVE_ALSA_MIDI], [test "x$have_alsa_midi" = xyes])
AC_MSG_NOTICE([ALSA sequencer MIDI module: $have_alsa_midi])

AC_ARG_ENABLE([jack-midi], AS_HELP_STRING([--disable-jack-midi], [Do not build native JACK MIDI]), [], [enable_jack_midi=yes])
have_jack_midi=no
JACK_MIDI_CFLAGS=""
JACK_MIDI_LIBS=""
if test "x$enable_jack_midi" != xno; then
  PKG_CHECK_MODULES([JACK_MIDI], [jack >= 0.109.0], [have_jack_midi=yes],
    [AC_CHECK_HEADER([jack/midiport.h],
      [AC_CHECK_LIB([jack], [jack_midi_get_event_count], [have_jack_midi=yes; JACK_MIDI_LIBS="-ljack"])])])
fi
AC_SUBST([JACK_MIDI_CFLAGS])
AC_SUBST([JACK_MIDI_LIBS])
AM_CONDITIONAL([HAVE_JACK_MIDI], [test "x$have_jack_midi" = xyes])
AC_MSG_NOTICE([JACK MIDI module: $have_jack_midi])

dnl The two native transports the tree has always carried: CoreMIDI on
dnl Darwin, the raw OSS device where OSS audio is.
have_coremidi=no
case "$host_os" in
    darwin*) have_coremidi=yes ;;
esac
AM_CONDITIONAL([HAVE_COREMIDI], [test "x$have_coremidi" = xyes])
AC_MSG_NOTICE([CoreMIDI module: $have_coremidi])
have_oss_midi="$have_output_oss"
case "$host_os" in
    openbsd*) have_oss_midi=yes ;; dnl raw MIDI devices need no OSS
esac
AM_CONDITIONAL([HAVE_OSS_MIDI], [test "x$have_oss_midi" = xyes])
AC_MSG_NOTICE([OSS MIDI module: $have_oss_midi])


default_output_audio_client="none"
if test "$have_wasapi" = yes; then
    default_output_audio_client="wasapi"
elif test "x$have_output_portaudio" = "xyes"; then
    default_output_audio_client="portaudio"
elif test "x$have_coreaudio" = "xyes"; then
    default_output_audio_client="coreaudio"
elif test "x$have_output_alsa" = "xyes"; then
    default_output_audio_client="alsa"
elif test "x$have_output_oss" = "xyes"; then
    default_output_audio_client="oss"
elif test "x$have_output_sndio" = "xyes"; then
    default_output_audio_client="sndio"
elif test "x$have_output_pipewire" = "xyes"; then
    default_output_audio_client="pipewire"
elif test "x$have_output_esd" = "xyes"; then
    default_output_audio_client="esd"
fi
AC_DEFINE_UNQUOTED([DEFAULT_OUTPUT_AUDIO_CLIENT], ["$default_output_audio_client"],
    [Default OutputPlugin audio client])
if test "x$default_output_audio_client" = "xnone"; then
    AC_MSG_WARN([No OutputPlugin audio backend found (WASAPI, PortAudio, CoreAudio, ALSA, OSS, sndio, PipeWire, or ESD)])
fi


dnl Checks for header files.
AC_HEADER_STDC

dnl Checks for typedefs, structures, and compiler characteristics.
AC_C_CONST
AC_C_INLINE

LT_VERSION_INFO="lt_current:lt_revision:lt_age"
AC_SUBST(LT_VERSION_INFO)

dnl Check plugin directory
AC_ARG_WITH(plugindir,
  [  --with-plugindir=dir    give the plugin directory],
  plugindir="$withval",
  plugindir='${libdir}/SpiralPlugins/${PACKAGE_VERSION}')
AC_SUBST(PLUGINDIR, $plugindir)

ssm_prefix=$prefix
test "x$ssm_prefix" = xNONE && ssm_prefix=$ac_default_prefix
ssm_exec_prefix=$exec_prefix
test "x$ssm_exec_prefix" = xNONE && ssm_exec_prefix=$ssm_prefix
SSM_PLUGIN_PATH=$plugindir
for ssm_dir in libdir exec_prefix prefix; do
  case $SSM_PLUGIN_PATH in
    '${libdir}'*) SSM_PLUGIN_PATH=$libdir${SSM_PLUGIN_PATH#'${libdir}'} ;;
    '${exec_prefix}'*) SSM_PLUGIN_PATH=$ssm_exec_prefix${SSM_PLUGIN_PATH#'${exec_prefix}'} ;;
    '${prefix}'*) SSM_PLUGIN_PATH=$ssm_prefix${SSM_PLUGIN_PATH#'${prefix}'} ;;
    *) break ;;
  esac
done
case $SSM_PLUGIN_PATH in
  *'${PACKAGE_VERSION}') SSM_PLUGIN_PATH=${SSM_PLUGIN_PATH%'${PACKAGE_VERSION}'}$PACKAGE_VERSION ;;
esac
case $SSM_PLUGIN_PATH in
  *'$'*) AC_MSG_ERROR([unresolved variable in plugin directory]) ;;
esac
AC_SUBST(SSM_PLUGIN_PATH)

dnl Check whether to enable debugging
AC_ARG_ENABLE(debug,  [  --enable-debug          enable debugging ],
        [ac_arg_debug="$enableval"], [ac_arg_debug="no"])

dnl Keep caller-supplied compiler flags (including the selected C++ standard).
if test "$ac_arg_debug" = "yes"; then
    CFLAGS="$CFLAGS -O0 -g"
    CXXFLAGS="$CXXFLAGS -O0 -g"
else
    AC_DEFINE([NO_DEBUG], [1], [Disable debug diagnostics])
fi

dnl build plugin list - plugins that do not require an optional component
dnl (i.e. Jack, and LADSPA)

PLUGINLIST="AmpPlugin AnotherFilterPlugin BeatMatchPlugin ComplexEnvelopePlugin ControllerPlugin \
CounterPlugin DelayPlugin DiskWriterPlugin DistributorPlugin EchoPlugin \
EnvFollowerPlugin EnvelopePlugin FilterPlugin FlipflopPlugin FormantFilterPlugin \
JoystickPlugin KeyboardPlugin LFOPlugin LogicPlugin MasherPlugin MatrixPlugin \
MeterPlugin MidiPlugin MixSwitchPlugin MixerPlugin MoogFilterPlugin NoisePlugin \
NoteSnapPlugin OperatorPlugin OscillatorPlugin PoshSamplerPlugin \
RingModPlugin SVFilterPlugin SampleHoldPlugin ScopePlugin SeqPlugin SeqSelectorPlugin \
SmoothPlugin SpiralLoopPlugin SplitSwitchPlugin SplitterPlugin StereoMixerPlugin \
StreamPlugin SwitchPlugin TranslatePlugin TransposePlugin TrigPlugin WaveShaperPlugin \
WaveTablePlugin XFadePlugin"

dnl Every plugin directory, whether or not this host can build it. SUBDIRS
dnl drives the build and has to follow the optional components, but a source
dnl distribution must carry them all: a tarball rolled where LADSPA is absent
dnl would otherwise omit a directory that configure still expects to find.
ALL_PLUGINLIST="JackPlugin $PLUGINLIST"

dnl Check whether jack is present or has been disabled
jack_message=""
AC_ARG_ENABLE(
    jack,
    [  --disable-jack          Do not build JackPlugin],
    [if test "$enableval" = "no"; then build_jack="n"; jack_message="manually disabled"; else build_jack="y"; fi],
    [build_jack="y"]
)
if test "$build_jack" = "y"; then
   AC_CHECK_HEADER(jack/jack.h, [build_jack="y"], [build_jack="n" ; jack_message="No jack/jack.h found"])
fi
if test "$build_jack" = "y"; then
   AC_CHECK_LIB(jack, jack_client_new, [build_jack="y"], [build_jack="n" ; jack_message="No libjack found"])
fi
if test "$build_jack" = "y" ; then
   AC_CHECK_LIB(jack, jack_client_open,
      [AC_DEFINE([HAVE_JACK_CLIENT_OPEN], [1], [Define if JACK provides jack_client_open])])
   AC_CHECK_LIB(jack, jack_free,
      [AC_DEFINE([HAVE_JACK_FREE], [1], [Define if JACK provides jack_free])])
   AC_CHECK_LIB(jack, jack_port_get_latency_range,
      [AC_DEFINE([HAVE_JACK_PORT_GET_LATENCY_RANGE], [1], [Define if JACK provides latency ranges])])
   PLUGINLIST="JackPlugin $PLUGINLIST"
fi

AM_CONDITIONAL([HAVE_JACK_CLIENT], [test "$build_jack" = "y"])
JACK_LIBS=""
if test "$build_jack" = "y"; then
   JACK_LIBS="-ljack"
fi
AC_SUBST([JACK_LIBS])

dnl Check whether LADSPA is present or has been disabled
dnl LADSPA is a header and a dlopen convention, with no library to link, so a
dnl host missing ladspa.h is no reason to drop the plugin: the bundled copy of
dnl the frozen 1.1 header is used instead. That keeps the plugin list the same
dnl everywhere, and lets a patch that names LADSPA devices keep their state on
dnl a machine that has no LADSPA plugins installed.
ladspa_message=""
LADSPA_CFLAGS=""
AC_ARG_ENABLE(
    ladspa,
    [  --disable-ladspa        Do not build the LADSPA device],
    [build_ladspa="n" ; ladspa_message="manually disabled"],
    [build_ladspa="y"]
)
if test "$build_ladspa" = "y"; then
   AC_CHECK_HEADER(ladspa.h,
      [ladspa_message="system ladspa.h"],
      [LADSPA_CFLAGS="-I\$(top_srcdir)/third-party/ladspa"
       ladspa_message="bundled ladspa.h (no system header)"])
fi
if test "$build_ladspa" = "y" ; then
   AC_DEFINE([HAVE_LADSPA], [1], [Build the LADSPA device into the host])
fi
AC_SUBST(LADSPA_CFLAGS)

AM_CONDITIONAL([BUILD_LADSPA], [test "$build_ladspa" = "y"])

dnl
dnl A LADSPA host with no plugins to host is not much of a demonstration, and
dnl Examples/Tutorial7-LADSPA.ssm asks for GVerb by name. These install under
dnl the application's own plugin directory rather than the system LADSPA one,
dnl so they overwrite nothing a distribution ships, and the host puts that
dnl directory first on the search path: LADSPAInfo keeps the first instance of
dnl a duplicated plugin ID, so the copy this build was tested against wins and
dnl anything the user installed stays available behind it.
dnl
dnl Packagers who would rather depend on their own swh-plugins can say
dnl --disable-bundled-ladspa.
AC_ARG_ENABLE(
    bundled-ladspa,
    [  --disable-bundled-ladspa Do not build the vendored LADSPA plugins],
    [bundle_ladspa="$enableval"],
    [bundle_ladspa="yes"]
)
if test "$bundle_ladspa" = "yes" -a "$build_ladspa" = "n"; then
   bundle_ladspa="no"
   bundled_ladspa_message="LADSPA device not built"
fi
bundle_cmt="$bundle_ladspa"
bundled_cmt_message="$bundled_ladspa_message"
AM_CONDITIONAL([BUNDLE_CMT], [test "$bundle_cmt" = "yes"])
bundle_blop="$bundle_ladspa"
bundled_blop_message="$bundled_ladspa_message"
AC_ARG_VAR([CC_FOR_BUILD], [C compiler for programs run on the build machine])
blop_build_wavegen=no
if test "$bundle_blop" = "yes"; then
   if test "$cross_compiling" = "yes"; then
      case "$host_os" in
         mingw*)
            AC_CHECK_PROGS([CC_FOR_BUILD], [cc gcc clang], [no])
            if test "$CC_FOR_BUILD" = no; then
               AC_MSG_ERROR([Set CC_FOR_BUILD to a native C compiler for BLOP wavegen])
            fi
            blop_build_wavegen=yes
            ;;
         *)
            bundle_blop="no"
            bundled_blop_message="cannot run wavegen when cross-compiling"
            ;;
      esac
   else
      AC_CHECK_HEADER([getopt.h], [
         AC_CHECK_FUNC([getopt_long], [], [bundle_blop=no])
      ], [bundle_blop=no])
      if test "$bundle_blop" = "no"; then
         bundled_blop_message="wavegen needs getopt_long and getopt.h"
      fi
   fi
fi
AM_CONDITIONAL([BUILD_NATIVE_WAVEGEN], [test "$blop_build_wavegen" = yes])
AM_CONDITIONAL([BUNDLE_BLOP], [test "$bundle_blop" = "yes"])

if test "$bundle_ladspa" = "yes"; then
   AC_MSG_CHECKING([whether the bundled swh-plugins sources are already generated])
   if test -f "$srcdir/third-party/swh-plugins/alias_1407.c"; then
      AC_MSG_RESULT([yes])
      AC_PATH_PROG([PERL], [perl], [perl])
   else
      AC_MSG_RESULT([no])
      AC_PATH_PROG([PERL], [perl], [no])
      if test "$PERL" = "no"; then
         bundle_ladspa="no"
         bundled_ladspa_message="perl not found, needed to generate the sources"
      else
         AC_MSG_CHECKING([for the perl modules makestub.pl uses, XML::Parser and List::MoreUtils])
         if "$PERL" -MXML::Parser -MList::MoreUtils -e 1 >/dev/null 2>&1; then
            AC_MSG_RESULT([yes])
         else
            AC_MSG_RESULT([no])
            bundle_ladspa="no"
            bundled_ladspa_message="perl modules XML::Parser and List::MoreUtils not found, needed to generate the sources"
         fi
      fi
   fi
fi
AM_CONDITIONAL([BUNDLE_LADSPA_PLUGINS], [test "$bundle_ladspa" = "yes"])

dnl Four of the bundled plugins are FFT based
dnl
dnl Single-precision FFTW, and only where the plugins are being bundled: the
dnl macOS application carries its own copy, so this adds a library to that
dnl bundle rather than a dependency to anyone's distribution build. Missing
dnl FFTW costs four plugins out of ninety-eight, so it is not worth failing
dnl over.
AC_ARG_ENABLE(
    spiral-fft,
    [  --enable-spiral-fft     Use SpiralFFT for the bundled SWH FFT plugins even if FFTW is present
  --disable-spiral-fft    Do not use SpiralFFT; skip those plugins when FFTW is missing],
    [spiral_fft_request="$enableval"],
    [spiral_fft_request="auto"]
)
have_fftw3f="no"
if test "$bundle_ladspa" = "yes"; then
   PKG_CHECK_MODULES([FFTW3F], [fftw3f >= 3.0],
      [have_fftw3f="yes"],
      [AC_CHECK_LIB([fftw3f], [fftwf_plan_dft_r2c_1d],
         [have_fftw3f="yes" ; FFTW3F_LIBS="-lfftw3f" ; FFTW3F_CFLAGS=""],
         [have_fftw3f="no"])])
   if test "$have_fftw3f" = "no" && test "$spiral_fft_request" = "no"; then
      AC_MSG_WARN([Single-precision FFTW was not found, so four of the bundled
swh-plugins will not be built: imp_1199 (Impulse convolver), mbeq_1197
(Multiband EQ), pitch_scale_1193 (Pitch Scaler) and pitch_scale_1194 (Higher
Quality Pitch Scaler). The other 95 are unaffected, and no example patch asks
for any of the four.

Install FFTW's development package and configure again to get all 99:
libfftw3-dev on Debian and Ubuntu, fftw-devel on Fedora, fftw-dev on Alpine,
fftw on Homebrew and MacPorts.

They can also be supplied later by a distribution's own swh-plugins package:
the host searches its own plugin directory first but keeps the system
directories behind it, so a plugin this build left out is still found there.])
   fi
fi
AC_SUBST(FFTW3F_CFLAGS)
AC_SUBST(FFTW3F_LIBS)

use_spiral_fft="no"
build_fft_plugins="no"
if test "$bundle_ladspa" = "yes"; then
   if test "$spiral_fft_request" = "yes"; then
      use_spiral_fft="yes"
      build_fft_plugins="yes"
   elif test "$spiral_fft_request" = "no"; then
      if test "$have_fftw3f" = "yes"; then
         build_fft_plugins="yes"
      fi
   else
      if test "$have_fftw3f" = "yes"; then
         build_fft_plugins="yes"
      else
         use_spiral_fft="yes"
         build_fft_plugins="yes"
      fi
   fi
fi
AM_CONDITIONAL([BUNDLE_LADSPA_FFTW], [test "$build_fft_plugins" = "yes"])
AM_CONDITIONAL([BUNDLE_LADSPA_SPIRAL_FFT], [test "$use_spiral_fft" = "yes"])

dnl Check whether liblrdf is present or has been disabled
lrdf_message=""
AC_ARG_ENABLE(
    lrdf,
    [  --disable-lrdf          Disable liblrdf for LADSPA Plugin],
    [use_liblrdf="n" ; lrdf_message="manually disabled"],
    [use_liblrdf="y"]
)
if test "$build_ladspa" = "n" ; then
   use_liblrdf="n"
   lrdf_message="LADSPA device not built"
fi
if test "$use_liblrdf" = "y"; then
   AC_CHECK_HEADER(lrdf.h, [use_liblrdf="y"], [use_liblrdf="n" ; lrdf_message="No lrdf.h found"])
fi
if test "$use_liblrdf" = "y"; then
   AC_CHECK_LIB(lrdf, lrdf_init, [use_liblrdf="y"], [use_liblrdf="n" ; lrdf_message="No liblrdf found"])
fi
if test "$use_liblrdf" = "y"; then
   AC_DEFINE(HAVE_LIBLRDF, , [Enable liblrdf support for LADSPA Plugin])
   LRDFLIBS="-llrdf"
   AC_SUBST(LRDFLIBS)
fi

dnl ALSA MIDI is decided once, above, for the Plugins/Midi module. There used
dnl to be a second AC_ARG_ENABLE here for the MidiPlugin's own ALSA path; it
dnl named the option alsa_midi, which derives the same enable_alsa_midi shell
dnl variable as the alsa-midi option above, so it read that option's default as
dnl a user-supplied value and took its disable branch on every single build.
dnl USE_ALSA_MIDI was therefore never defined, USE_OSS_MIDI always was, and
dnl AMIDILIBS was always empty -- on hosts where ALSA was plainly present. None
dnl of those three are read anywhere in the tree any more, so the block is gone
dnl rather than repaired; $have_alsa_midi is the live answer.

dnl Check whether libsndfile is present or has been disabled
sndfile_message=""
AC_ARG_ENABLE(
    sndfile,
    [  --disable-sndfile       Disable libsndfile for waveform loading],
    [use_sndfile="n" ; sndfile_message="manually disabled"],
    [use_sndfile="y"]
)
if test "$use_sndfile" = "y"; then
   AC_CHECK_HEADER(sndfile.h, [use_sndfile="y"], [use_sndfile="n" ; sndfile_message="No sndfile.h found"])
fi
if test "$use_sndfile" = "y"; then
   AC_CHECK_LIB(sndfile, sf_open, [use_sndfile="y"], [use_sndfile="n" ; sndfile_message="No libsndfile found"])
fi
if test "$use_sndfile" = "y"; then
   AC_DEFINE(USE_LIBSNDFILE, , [Enable libsndfile for waveform loading])
   SFLIBS="-lsndfile"
   AC_SUBST(SFLIBS)
fi

dnl Checks for library functions.

AC_CHECK_HEADERS(math.h)
AC_CHECK_LIB(m, sin)

dnl AC_CHECK_HEADERS(X11/Xlib.h)
dnl AC_CHECK_LIB(X11, XDisplayName)
dnl AC_CHECK_LIB(Xext, main)

AC_PATH_PROG(FLTK_CONFIG, fltk-config, no)
if test "$FLTK_CONFIG" = "no"; then
  AC_PATH_XTRA
  LIBGL=""
  CPPFLAGS="$CPPFLAGS $X_CFLAGS"
  AC_CHECK_HEADERS(GL/gl.h)
  if test $ac_cv_header_GL_gl_h = "yes" ; then
    AC_CHECK_LIB(GL, glBegin, LIBGL="-lGL")
  fi
  AC_CHECK_HEADERS(FL/Fl.h)
  if test $ac_cv_header_FL_Fl_h = "no" ; then
    echo "*** FLTK headers missing."
    exit 1
  fi
  AC_CHECK_LIB(fltk, main)
  FLTK_CXXFLAGS="$X_CFLAGS"
  FLTK_CFLAGS="$FLTK_CXXFLAGS"
  FLTK_LIBS="$X_LIBS -lfltk $LIBGL"
else
  FLTK_CXXFLAGS=`$FLTK_CONFIG $fltk_config_args --cxxflags`
  FLTK_CFLAGS=`$FLTK_CONFIG $fltk_config_args --cxxflags`
  FLTK_LIBS=`$FLTK_CONFIG $fltk_config_args --ldflags`
dnl This caused problems for debian users,
dnl It would be nice to find a more robust way of doing it.
dnl  if test "${FLTK_LIBS/*-rpath*/yes}" != "yes"; then
dnl    echo "*** FLTK needs to be configured with --enable-shared"
dnl   exit 1
dnl  fi
fi
AC_SUBST(FLTK_CXXFLAGS)
WIDGET_FLTK_CXXFLAGS=
for flag in $FLTK_CXXFLAGS; do
  case "$flag" in
    -I*/FL/images) ;;
    *) WIDGET_FLTK_CXXFLAGS="$WIDGET_FLTK_CXXFLAGS $flag" ;;
  esac
done
AC_SUBST(WIDGET_FLTK_CXXFLAGS)
AC_SUBST(FLTK_CFLAGS)
AC_SUBST(FLTK_LIBS)

dnl FLTK keeps its picture readers in a library of their own, and reads SVG only
dnl from 1.4. Without them the icons built into the plugins are used.
FLTK_IMAGE_LIBS=
if test "$FLTK_CONFIG" != "no"; then
  ssm_image_libs=`$FLTK_CONFIG $fltk_config_args --use-images --ldflags 2>/dev/null`
  ssm_saved_CPPFLAGS=$CPPFLAGS
  ssm_saved_LIBS=$LIBS
  CPPFLAGS="$CPPFLAGS $WIDGET_FLTK_CXXFLAGS"
  LIBS="$ssm_image_libs $LIBS"
  AC_LANG_PUSH([C++])
  AC_MSG_CHECKING([whether FLTK reads PNG])
  AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <FL/Fl_PNG_Image.H>]], [[Fl_PNG_Image image("");]])],
    [AC_MSG_RESULT([yes])
     FLTK_IMAGE_LIBS=$ssm_image_libs
     AC_DEFINE([HAVE_FLTK_PNG], [1], [FLTK reads PNG pictures])],
    [AC_MSG_RESULT([no])])
  AC_MSG_CHECKING([whether FLTK reads SVG])
  AC_LINK_IFELSE([AC_LANG_PROGRAM([[#include <FL/Fl_SVG_Image.H>]], [[Fl_SVG_Image image("");]])],
    [AC_MSG_RESULT([yes])
     FLTK_IMAGE_LIBS=$ssm_image_libs
     AC_DEFINE([HAVE_FLTK_SVG], [1], [FLTK reads SVG pictures])],
    [AC_MSG_RESULT([no])])
  AC_LANG_POP([C++])
  CPPFLAGS=$ssm_saved_CPPFLAGS
  LIBS=$ssm_saved_LIBS
fi
AC_SUBST(FLTK_IMAGE_LIBS)

AC_CHECK_HEADERS(dlfcn.h)
AC_SEARCH_LIBS([dlopen], [dl])

dnl Loadable module extension as libtool builds it for this host (-module).
case "$host_os" in
    cygwin*|mingw*) plugin_module_ext=".dll" ;;
    *) plugin_module_ext=".so" ;;
esac
AC_SUBST([plugin_module_ext])
AC_DEFINE_UNQUOTED([PLUGIN_MODULE_EXT], ["$plugin_module_ext"], [Loadable plugin module extension])
AC_SEARCH_LIBS([pthread_create], [pthread], [],
    [AC_MSG_ERROR([POSIX threads are required])])

dnl libSpumoni (ZIP/tar) needs zlib. It is a convenience library inside
dnl libspiralcore, so zlib follows it in libspiralcore's LIBADD.
AC_CHECK_HEADER([zlib.h], [], [AC_MSG_ERROR([zlib.h is required to build libSpumoni])])
AC_CHECK_LIB([z], [deflate], [ZLIB_LIBS="-lz"], [AC_MSG_ERROR([libz is required to build libSpumoni])])
AC_SUBST([ZLIB_LIBS])

dnl FLTK includes windows.h, whose RPC and COM parts have a byte that clashes
dnl with C++17's own. Nothing here wants them that doesn't ask for them.
dnl In strict C++ modes the controls also need MinGW to expose M_PI.
case "$host_os" in
    mingw*) CPPFLAGS="$CPPFLAGS -DWIN32_LEAN_AND_MEAN -D_USE_MATH_DEFINES" ;;
esac

dnl Its system calls are in one source per platform.
case "$host_os" in
    mingw*) spumoni_system=windows ;;
    *) spumoni_system=posix ;;
esac
AM_CONDITIONAL([SPUMONI_WINDOWS], [test "$spumoni_system" = windows])

dnl The existing Apple MIDI implementation uses these system frameworks.
MIDI_LIBS=""
case "$host_os" in
    darwin*) MIDI_LIBS="-framework CoreMIDI -framework CoreFoundation" ;;
esac
AC_SUBST([MIDI_LIBS])
AM_CONDITIONAL([MACOS_BUNDLE], [test "x$MIDI_LIBS" != x])

case "$host_os" in
    darwin*) atomic_clock=mach ;;
    mingw*) atomic_clock=windows ;;
    *)
        atomic_clock=posix
        AC_SEARCH_LIBS([clock_gettime], [rt], [],
            [AC_MSG_ERROR([A monotonic clock is required])])
        AC_SEARCH_LIBS([clock_nanosleep], [rt],
            [AC_DEFINE([HAVE_CLOCK_NANOSLEEP], [1], [Support absolute monotonic waits])])
        ;;
esac
AM_CONDITIONAL([ATOMIC_CLOCK_MACH], [test "$atomic_clock" = mach])
AM_CONDITIONAL([ATOMIC_CLOCK_WINDOWS], [test "$atomic_clock" = windows])
AM_CONDITIONAL([ATOMIC_CLOCK_POSIX], [test "$atomic_clock" = posix])
AM_CONDITIONAL([HAVE_ATOMIC_CLOCK], [true])
AC_DEFINE([HAVE_ATOMIC_CLOCK], [1], [The core provides a platform AtomicClock])
AC_MSG_NOTICE([AtomicClock: $atomic_clock])

dnl Do we need png?????
dnl AC_CHECK_HEADERS(png.h)
dnl AC_CHECK_LIB(png, png_get_copyright)

AC_SUBST(CFLAGS)
AC_SUBST(CXXFLAGS)
dnl The LADSPA device is built in, but its editor is still a module.
GUI_PLUGINLIST=""
if test "$build_ladspa" = "y"; then
    GUI_PLUGINLIST="LADSPAPlugin"
fi
for plugin in $PLUGINLIST; do
    case "$plugin" in
        SampleHoldPlugin) ;;
        *) GUI_PLUGINLIST="$GUI_PLUGINLIST $plugin" ;;
    esac
done
dnl The same exclusion over every plugin, for the distribution list.
ALL_GUI_PLUGINLIST="LADSPAPlugin"
for plugin in $ALL_PLUGINLIST; do
    case "$plugin" in
        SampleHoldPlugin) ;;
        *) ALL_GUI_PLUGINLIST="$ALL_GUI_PLUGINLIST $plugin" ;;
    esac
done
AC_SUBST(GUI_PLUGINLIST)
AC_SUBST(PLUGINLIST)
AC_SUBST(ALL_GUI_PLUGINLIST)
AC_SUBST(ALL_PLUGINLIST)

AC_PATH_PROG([XSLTPROC], [xsltproc])
AC_PATH_PROG([RSVG_CONVERT], [rsvg-convert])
AC_PATH_PROGS([MAGICK], [magick convert])
AM_CONDITIONAL([HAVE_ICON_TOOLS],
	[test -n "$XSLTPROC" && test -n "$RSVG_CONVERT" && test -n "$MAGICK"])

dnl Modify the output files.
AC_OUTPUT(
libs/libSpumoni/Makefile
SpiralSynthPluginLocation.h
Makefile
GUI/Makefile
GUI/Controls/Makefile
GUI/Widgets/Makefile
libs/libspiralcore/Makefile
Plugins/Makefile
Plugins/Audio/Makefile
Plugins/Audio/PortAudio/Makefile
Plugins/Audio/CoreAudio/Makefile
Plugins/Audio/WASAPI/Makefile
Plugins/Audio/ALSA/Makefile
Plugins/Audio/OSS/Makefile
Plugins/Audio/Sndio/Makefile
Plugins/Audio/PipeWire/Makefile
Plugins/Audio/ESD/Makefile
Plugins/Audio/JACK/Makefile
Plugins/Midi/Makefile
Plugins/Midi/RtMidi/Makefile
Plugins/Midi/ALSA/Makefile
Plugins/Midi/JACK/Makefile
Plugins/Midi/CoreMIDI/Makefile
Plugins/Midi/OSS/Makefile
Plugins/Devices/Makefile
Plugins/Panels/Makefile
third-party/swh-plugins/Makefile
third-party/cmt/Makefile
third-party/blop/Makefile
Plugins/Panels/AmpPlugin/Makefile
Plugins/Panels/AnotherFilterPlugin/Makefile
Plugins/Panels/BeatMatchPlugin/Makefile
Plugins/Panels/ComplexEnvelopePlugin/Makefile
Plugins/Panels/ControllerPlugin/Makefile
Plugins/Panels/CounterPlugin/Makefile
Plugins/Panels/DelayPlugin/Makefile
Plugins/Panels/DiskWriterPlugin/Makefile
Plugins/Panels/DistributorPlugin/Makefile
Plugins/Panels/EchoPlugin/Makefile
Plugins/Panels/EnvFollowerPlugin/Makefile
Plugins/Panels/EnvelopePlugin/Makefile
Plugins/Panels/FilterPlugin/Makefile
Plugins/Panels/FlipflopPlugin/Makefile
Plugins/Panels/FormantFilterPlugin/Makefile
Plugins/Panels/JackPlugin/Makefile
Plugins/Panels/JoystickPlugin/Makefile
Plugins/Panels/KeyboardPlugin/Makefile
Plugins/Panels/LADSPAPlugin/Makefile
Plugins/Panels/LFOPlugin/Makefile
Plugins/Panels/LogicPlugin/Makefile
Plugins/Panels/MasherPlugin/Makefile
Plugins/Panels/MatrixPlugin/Makefile
Plugins/Panels/MeterPlugin/Makefile
Plugins/Panels/MidiPlugin/Makefile
Plugins/Panels/MixSwitchPlugin/Makefile
Plugins/Panels/MixerPlugin/Makefile
Plugins/Panels/MoogFilterPlugin/Makefile
Plugins/Panels/NoisePlugin/Makefile
Plugins/Panels/NoteSnapPlugin/Makefile
Plugins/Panels/OperatorPlugin/Makefile
Plugins/Panels/OscillatorPlugin/Makefile
Plugins/Panels/PoshSamplerPlugin/Makefile
Plugins/Panels/RingModPlugin/Makefile
Plugins/Panels/SVFilterPlugin/Makefile
Plugins/Panels/ScopePlugin/Makefile
Plugins/Panels/SeqPlugin/Makefile
Plugins/Panels/SeqSelectorPlugin/Makefile
Plugins/Panels/SmoothPlugin/Makefile
Plugins/Panels/SpiralLoopPlugin/Makefile
Plugins/Panels/SplitSwitchPlugin/Makefile
Plugins/Panels/SplitterPlugin/Makefile
Plugins/Panels/StereoMixerPlugin/Makefile
Plugins/Panels/StreamPlugin/Makefile
Plugins/Panels/SwitchPlugin/Makefile
Plugins/Panels/TranslatePlugin/Makefile
Plugins/Panels/TransposePlugin/Makefile
Plugins/Panels/TrigPlugin/Makefile
Plugins/Panels/WaveShaperPlugin/Makefile
Plugins/Panels/WaveTablePlugin/Makefile
Plugins/Panels/XFadePlugin/Makefile
Plugins/Devices/AmpPlugin/Makefile
Plugins/Devices/AnotherFilterPlugin/Makefile
Plugins/Devices/BeatMatchPlugin/Makefile
Plugins/Devices/ComplexEnvelopePlugin/Makefile
Plugins/Devices/ControllerPlugin/Makefile
Plugins/Devices/CounterPlugin/Makefile
Plugins/Devices/DelayPlugin/Makefile
Plugins/Devices/DiskWriterPlugin/Makefile
Plugins/Devices/DistributorPlugin/Makefile
Plugins/Devices/EchoPlugin/Makefile
Plugins/Devices/EnvFollowerPlugin/Makefile
Plugins/Devices/EnvelopePlugin/Makefile
Plugins/Devices/FilterPlugin/Makefile
Plugins/Devices/FlipflopPlugin/Makefile
Plugins/Devices/FormantFilterPlugin/Makefile
Plugins/Devices/JackPlugin/Makefile
Plugins/Devices/JoystickPlugin/Makefile
Plugins/Devices/KeyboardPlugin/Makefile
Plugins/Devices/LFOPlugin/Makefile
Plugins/Devices/LogicPlugin/Makefile
Plugins/Devices/MasherPlugin/Makefile
Plugins/Devices/MatrixPlugin/Makefile
Plugins/Devices/MeterPlugin/Makefile
Plugins/Devices/MidiPlugin/Makefile
Plugins/Devices/MixSwitchPlugin/Makefile
Plugins/Devices/MixerPlugin/Makefile
Plugins/Devices/MoogFilterPlugin/Makefile
Plugins/Devices/NoisePlugin/Makefile
Plugins/Devices/NoteSnapPlugin/Makefile
Plugins/Devices/OperatorPlugin/Makefile
Plugins/Devices/OscillatorPlugin/Makefile
Plugins/Devices/PoshSamplerPlugin/Makefile
Plugins/Devices/RingModPlugin/Makefile
Plugins/Devices/SVFilterPlugin/Makefile
Plugins/Devices/SampleHoldPlugin/Makefile
Plugins/Devices/ScopePlugin/Makefile
Plugins/Devices/SeqPlugin/Makefile
Plugins/Devices/SeqSelectorPlugin/Makefile
Plugins/Devices/SmoothPlugin/Makefile
Plugins/Devices/SpiralLoopPlugin/Makefile
Plugins/Devices/SplitSwitchPlugin/Makefile
Plugins/Devices/SplitterPlugin/Makefile
Plugins/Devices/StereoMixerPlugin/Makefile
Plugins/Devices/StreamPlugin/Makefile
Plugins/Devices/SwitchPlugin/Makefile
Plugins/Devices/TranslatePlugin/Makefile
Plugins/Devices/TransposePlugin/Makefile
Plugins/Devices/TrigPlugin/Makefile
Plugins/Devices/WaveShaperPlugin/Makefile
Plugins/Devices/WaveTablePlugin/Makefile
Plugins/Devices/XFadePlugin/Makefile
)

printf '\nConfig options:\n'
printf '%35s - ' "libsndfile support for wave loading"
if test "$use_sndfile" = "y"; then
   printf 'Enabled\n'
else
   printf 'Disabled - %s\n' "$sndfile_message"
fi
printf '%35s - ' "Jack support (via JackPlugin)"
if test "$build_jack" = "y"; then
   printf 'Enabled\n'
else
   printf 'Disabled - %s\n' "$jack_message"
fi
printf '%35s - ' "LADSPA support (built-in device)"
if test "$build_ladspa" = "y"; then
   printf 'Enabled - %s\n' "$ladspa_message"
else
   printf 'Disabled - %s\n' "$ladspa_message"
fi
printf '%35s - ' "Bundled swh-plugins (LADSPA set)"
if test "$bundle_ladspa" = "yes"; then
   if test "$use_spiral_fft" = "yes"; then
      printf 'Enabled - all 99, SpiralFFT for the FFT based ones\n'
   elif test "$build_fft_plugins" = "yes"; then
      printf 'Enabled - all 99, FFTW found\n'
   else
      printf 'Enabled - 95 of 99, no FFTW for the FFT based ones\n'
   fi
else
   printf 'Disabled - %s\n' "${bundled_ladspa_message:-manually disabled}"
fi
printf '%35s - ' "Bundled CMT (LADSPA set)"
if test "$bundle_cmt" = "yes"; then
   printf 'Enabled - Freeverb and the rest of CMT 1.18\n'
else
   printf 'Disabled - %s\n' "${bundled_cmt_message:-manually disabled}"
fi
printf '%35s - ' "Bundled BLOP (LADSPA set)"
if test "$bundle_blop" = "yes"; then
   printf 'Enabled - 23 modules from BLOP 0.2.8, excluding the quantisers\n'
else
   printf 'Disabled - %s\n' "${bundled_blop_message:-manually disabled}"
fi
printf '%35s - ' "liblrdf support for the LADSPA device"
if test "$use_liblrdf" = "y"; then
   printf 'Enabled\n'
else
   printf 'Disabled - %s\n' "$lrdf_message"
fi

dnl The modules decided above only reached the log as AC_MSG_NOTICE lines, which
dnl scroll past. A release build is judged on which backends it actually got.
printf '\nAudio output modules:\n'
printf '%35s - %s\n' "ALSA"      "$alsa_output_message"
printf '%35s - %s\n' "OSS"       "$oss_output_message"
printf '%35s - %s\n' "sndio"     "$sndio_message"
printf '%35s - %s\n' "PortAudio" "$portaudio_message"
printf '%35s - %s\n' "PipeWire"  "$pipewire_message"
printf '%35s - %s\n' "ESD"       "$have_output_esd"
printf '%35s - %s\n' "CoreAudio" "$have_coreaudio"

printf '\nMIDI modules:\n'
printf '%35s - %s\n' "ALSA sequencer" "$have_alsa_midi"
printf '%35s - %s\n' "JACK"           "$have_jack_midi"
printf '%35s - %s\n' "OSS"            "$have_oss_midi"
printf '%35s - %s\n' "RtMidi"         "$have_rtmidi"
printf '%35s - %s\n' "CoreMIDI"       "$have_coremidi"

printf '\n%35s - %s\n' "AtomicClock" "$atomic_clock"
printf '%35s - %s\n' "Install prefix" "$prefix"
dnl Not the plugin directory: $plugindir still holds the unexpanded make
dnl variables at this point, and printing those is worse than printing nothing.
printf '\n'
