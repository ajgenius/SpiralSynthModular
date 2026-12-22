# CMT 1.18 - Richard Furse

<https://www.ladspa.org/cmt/> - `doc/COPYING`, `doc/license.html`

`cmt_1.18.tgz` SHA256 `a82f8636de1f4ada386a199a017a9cd775a49b49e716b11e8dd3f723c93df6ca`

Freeverb: Jezar at Dreampoint, public domain.

Local fixes: port labels, `src/delay.cpp` and `src/ambisonic.cpp`.

The feedback delay instances (including 1060) reserve five port slots.
The B-format decoders (1091 and 1092) read each input once per frame,
using the same sample for first and second order terms. This interpretation
of the second order terms can change the sound of those decoders. The cube
decoder writes its upper four channels to their own outputs.
