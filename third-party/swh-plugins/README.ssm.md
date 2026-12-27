# swh-plugins (Steve Harris' LADSPA plugins), vendored

Source: <https://github.com/swh/ladspa>, GPL-2.0-or-later. `COPYING` and `AUTHORS`
are upstream's. The reverb this project's LADSPA tutorial needs, GVerb, is
Juhana Sadeharju's DSP with Steve Harris' LADSPA wrapper.

## Why these are in the tree

LADSPA is a header and a `dlopen` convention, so the LADSPA host builds anywhere,
but a host is useless with no plugins to host. macOS packages nothing of the sort,
which left `Examples/Tutorial7-LADSPA.ssm` unopenable on a Mac - it asks for GVerb
by name.

They are built everywhere, because nothing collides. These install under the
application's own plugin directory (`<plugins>/ladspa`), not the system
`/usr/lib/ladspa`, so a distribution's own swh-plugins package is untouched. Both
sets can be present: the host puts its own directory first on the search path and
LADSPAInfo keeps the first instance of a duplicated plugin ID, so the copy this
build was tested against is the one that loads, and anything else the user has
installed stays available behind it.

Packagers who would rather depend on their distribution's build can configure
with `--disable-bundled-ladspa`.

## What was changed

SSM guards the gain calculation in `satan_maximiser_1408.xml`. The minimum
knee setting (−90 dB) maps to zero. On silence or at the end of a decay the
reciprocal gain can then overflow, sending invalid samples into downstream
effects. The bundled plugin uses zero gain when the reciprocal would overflow.

Upstream's `configure.ac`, `Makefile.am` and `autogen.sh`
are not vendored, because SSM builds these with its own build system; `config.h`
here replaces the one upstream's configure would have generated, and is described
in its own comment.

The C is not stored in the tree. Upstream generates it from the `*.xml` plugin
descriptions with `makestub.pl`, and so do we, at build time - Perl is the only
build-time tool this needs.

## One restored from upstream's history

`lookahead_limiter_1435.xml` is upstream's last version of the Lookahead
limiter, from swh/ladspa 485075eaf431. It was added on 2003-01-09, dropped from
upstream's build on 2004-07-17 as "broken beyond repair" when
`fast_lookahead_limiter_1913` replaced it, and its source removed on 2017-11-03
(swh/ladspa #56). Patches saved while it shipped still ask for ID 1435, and
lose their sound without it, so it is built here unchanged. New patches should
use the fast lookahead limiter.

## What is not built

94 of the 99 build with no dependency beyond libm. The rest are skipped rather
than pulling libraries into a bundle for four plugins:

| plugin | needs |
| --- | --- |
| `gsm_1215` | libgsm |
| `imp_1199`, `mbeq_1197`, `pitch_scale_1193`, `pitch_scale_1194` | FFTW (the sources want FFTW 2's `rfftw.h`) |

`util/pitchscale.c` belongs to the FFTW set and is skipped with it.

Configure says so rather than leaving it to be discovered: a build without FFTW
warns, names the four and the package that would supply it, and the summary line
reads `95 of 99` instead of `all 99`. They can also arrive later from a
distribution's own swh-plugins package, because the host puts its own plugin
directory in front of the system ones rather than in place of them.
