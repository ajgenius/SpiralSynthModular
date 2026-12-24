# Output audio backends

Output and JACK share the host presentation clock. Output devices use the
audio client selected in the existing preferences. The native callbacks
transfer samples between the hardware and the engine's queues. The engine
renders the graph.

Only Dummy is built in. Configure enables the other backends as modules when
their dependencies are available. A module whose library is missing when SSM
starts is reported and skipped.

| Output | Configure switch to omit it |
| --- | --- |
| ALSA | `--disable-alsa-output` |
| CoreAudio | `--disable-coreaudio` |
| ESD | `--disable-esd` |
| JACK, with its device | `--disable-jack` |
| OSS | `--disable-oss-output` |
| PipeWire | `--disable-pipewire` |
| PortAudio | `--disable-portaudio` |
| sndio, for OpenBSD | `--disable-sndio` |
| WASAPI | `--disable-wasapi` |

Rebuild the host, core library and modules together when updating this
version. Legacy positional patches retain their existing device records.
The host's audio driver choice stays in the preferences.

See [Audio transport](AUDIO-TRANSPORT.md) for callback timing, queue
ownership and the limits of software clock measurements.
