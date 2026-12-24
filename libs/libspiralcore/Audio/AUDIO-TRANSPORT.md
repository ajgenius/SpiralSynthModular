# Audio transport contract

`AudioClient` is a native I/O adapter. `AudioStream` moves already rendered audio
between its native callback (or a bounded polling worker) and the engine.
`PresentationClock` supplies one engine timeline. These classes have no GUI or
Spicy dependency and remain C++03 compatible.

## Time and ownership

`AudioCycleTiming` describes the first native sample's ADC and DAC times, in
seconds on `AudioMonotonicTime()`. `GetChannelTime` accounts for different port
latencies. Callback arrival, musical transport position, and physical playback
time are distinct. Drivers without hardware timestamps identify their queue-depth
estimate with `Estimated`.

`AudioStamp` gives a graph block's monotonically increasing frame, generation,
first presentation time, and seconds per sample. A musical locate never rewinds
this frame counter. A locate, a format change that rebuilds every stream, or a
long engine stall establishes a new generation. A device joining, leaving or
jumping does not: the others keep playing. Readers reject expired generations
and preserve future ones until the engine selects them.

The host cycle gate protects stream registration, graph execution, control,
configuration, and destruction. The host copies only a scalar sleep duration
before releasing that gate. A native callback touches its own `AudioStream` and
native buffers; it never enters the graph or host gate. Each audio queue has one
producer and one consumer. A bounded triple-buffer mailbox publishes clock
snapshots without retry loops or locks.

`Attach` prepares a client. Configure queues and install the callback before
`Start`. Stop the polling worker, then detach the native client before freeing or
reconfiguring its queues. Callback I/O allocates nothing. Non-callback clients
must bound `WaitForCycle` and use nonblocking reads/writes; short I/O fails the
stream so control can reopen it. No callback closes its own device.

## Alignment and rate conversion

The host renders ahead of the maximum attached output latency, native/engine
periods, and resampler lookahead. All outputs receive the same presentation stamp.
A callback reads the samples for its own DAC time, including per-channel latency,
using a windowed-sinc converter. Different rates and callback phases therefore do
not acquire separate FIFO delays. No device leads: stamps advance by the nominal
rate on the shared clock, and native timestamps place each device against them.

Capture uses the same timeline with a common explicit input-to-output delay. Its
lookback includes render-ahead, maximum input latency, native periods and filter
lookahead. This favors coherent routing over minimum latency for one endpoint.

An underrun produces silence for missing time. Late audio is discarded, rather
than played late forever. Queues retain bounded filter history and reject
repeated/reordered frames. Storage is fixed while running; configuration rejects
formats exceeding a 128 MiB queue/scratch budget per stream.

JACK supplies its sample count and connected-port latency. CoreAudio supplies HAL host
time plus hardware/stream latency. PortAudio supplies ADC/DAC callback times
mapped from its stream clock. ALSA uses monotonic status timestamps and reported
PCM delay when available; older ALSA and OSS use query-time delay estimates. OSS
drivers without playback-delay reporting cannot attach to this transport.
PipeWire supplies monotonic playback timestamps; capture timing remains estimated. ESD is a compatibility backend with estimated timing because it exposes no server/DAC clock. PipeWire alone requires C++11; its headers and flags stay inside its optional module.

Driver-reported latency cannot account for unreported external converters or
acoustic paths; mixed hardware still needs loopback measurement.

## The session clock

`SessionClock` is the `AtomicClock` that the graph runs on, and it relates every
device to the graph's time. It follows another one: normally `AtomicClock::Platform()`,
or the clock of a server whose samples all its clients count, while one of those is
delivering cycles (`AudioClient::Clock`). JACK's is `JackAtomicClock`, in its module. The server's samples then pass unconverted at the engine's
rate, and each host-timed device is converted to follow it. The count is placed by
when its callbacks arrive, taking the least late of each fifth of a second.

Only the graph thread converts between the two. A callback works in its own
device's time, and queued stamps are translated as they are written or read. A
change of clock moves the pace, never the time reached, and applies from the next
block, so other outputs hear nothing. If the count jumps, only its own clients
restart. When cycles stop, the pace is held for a second before the host's clock
takes over.

## Time and deadlines

`AtomicClock` is the one clock interface. `AtomicClock::Platform()` is the
implementation for the system SSM was built for: Mach time on macOS, the
performance counter on Windows and `CLOCK_MONOTONIC` on Linux and BSD. All native
audio timestamps are its monotonic seconds. Linux needs no ALSA timer for this.
Each blocking worker has its own waiter, so a timeout cannot wake a second
client or advance its transport. Dummy can be used without an audio device. It has
no time of its own: it waits on the session clock and is given the graph's samples
unconverted, whatever drives that clock.

Render deadlines follow the nominal frame rate from a whole sample of that
clock, less the lead the attached streams need. A device callback publishes
timing and never waits for a timer tick. The engine releases the graph lock
before it waits on the session clock, until the next block is due or for 5 ms at
most, so that commands from the editors are not held up. A stopped or relocated musical transport leaves the
monotonic timebase running.

## Backend extraction boundary

`PluginManager` owns library handles and discovery. `AudioBackendRegistry` validates descriptors, selects clients and tracks their lifetime; it refuses unload while clients remain live and removes module descriptors before `dlclose`. JACK, PortAudio, CoreAudio, ALSA, OSS, PipeWire and ESD are loadable modules; Dummy registers through the same interface as a built-in. The JACK device and Output reach JACK through `RoutedAudioClient`, so neither links its library. Each factory creates an independent native client.

`AudioTimeline` coordinates one engine's presentation clock, stream membership, capture lookback and pacing. The hub supplies host/session policy. `AudioClient`, `AudioTiming`, `AudioStream`, `TimedAudioBuffer`, `PresentationClock`, `AudioTimeline`, loader and registry sources can therefore remain identical between hosts. Named JACK devices and Output use this same transport contract.

Automated regressions exercise unequal rates and periods, fractional callback
phases, per-channel latency, positive/negative clock drift, capture alignment,
queue overflow and recovery, generation changes, native frame wrap, allocation
freedom inside transfer callbacks, and bounded worker shutdown. Physical loopback
and listening tests remain separate from these deterministic checks.

Module sources and tests live in `Plugins/Audio/<Backend>`. Configure builds every supported module it detects; `--disable-portaudio`, `--disable-coreaudio`, `--disable-alsa-output`, `--disable-oss-output`, `--disable-pipewire` and `--disable-esd` opt out individually. ESD's socket-pair fixture runs even when libesd is absent. The module loader regression covers independent instances, unload refusal, descriptor removal and reload for every configured module. PipeWire's runtime test starts an isolated server with no hardware nodes.
