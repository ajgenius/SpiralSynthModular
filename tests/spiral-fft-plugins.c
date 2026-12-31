#include <dlfcn.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ladspa.h"

#define N 48000
#define BLOCK 256

typedef const LADSPA_Descriptor *(*desc_fn)(unsigned long);

static desc_fn load_desc(const char *path)
{
	void *h = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if (!h)
	{
		fprintf(stderr, "dlopen %s: %s\n", path, dlerror());
		exit(1);
	}
	desc_fn f = (desc_fn)dlsym(h, "ladspa_descriptor");
	if (!f)
	{
		fprintf(stderr, "no descriptor in %s\n", path);
		exit(1);
	}
	return f;
}

static void fill_input(float *x, unsigned n)
{
	unsigned i;
	unsigned rng = 12345;
	for (i = 0; i < n; ++i)
	{
		float t = (float)i / 48000.0f;
		rng = rng * 1664525u + 1013904223u;
		float noise = ((rng >> 8) & 0xffff) / 32768.0f - 1.0f;
		x[i] = 0.4f * sinf(2.0f * 3.14159265f * 220.0f * t)
		     + 0.2f * sinf(2.0f * 3.14159265f * 997.0f * t)
		     + 0.05f * noise;
	}
}

typedef struct
{
	LADSPA_Handle h;
	const LADSPA_Descriptor *d;
	float *controls;
	float latency;
} Inst;

static Inst make(desc_fn fn, const float *ctrl, unsigned nctrl)
{
	Inst in;
	unsigned long p;
	in.d = fn(0);
	in.h = in.d->instantiate(in.d, 48000);
	in.controls = calloc(in.d->PortCount, sizeof(float));
	in.latency = 0;
	for (p = 0; p < in.d->PortCount; ++p)
	{
		LADSPA_PortDescriptor pd = in.d->PortDescriptors[p];
		if (LADSPA_IS_PORT_CONTROL(pd) && LADSPA_IS_PORT_INPUT(pd))
		{
			in.controls[p] = (p < nctrl) ? ctrl[p] : 0.0f;
			in.d->connect_port(in.h, p, &in.controls[p]);
		}
		else if (LADSPA_IS_PORT_CONTROL(pd) && LADSPA_IS_PORT_OUTPUT(pd))
		{
			in.d->connect_port(in.h, p, &in.latency);
		}
	}
	if (in.d->activate)
		in.d->activate(in.h);
	return in;
}

static void run(Inst *in, const float *input, float *output, unsigned n)
{
	unsigned long p, audio_in = 0, audio_out = 0;
	unsigned pos = 0;
	for (p = 0; p < in->d->PortCount; ++p)
	{
		if (LADSPA_IS_PORT_AUDIO(in->d->PortDescriptors[p]) && LADSPA_IS_PORT_INPUT(in->d->PortDescriptors[p]))
			audio_in = p;
		if (LADSPA_IS_PORT_AUDIO(in->d->PortDescriptors[p]) && LADSPA_IS_PORT_OUTPUT(in->d->PortDescriptors[p]))
			audio_out = p;
	}
	while (pos < n)
	{
		unsigned chunk = n - pos;
		if (chunk > BLOCK)
			chunk = BLOCK;
		in->d->connect_port(in->h, audio_in, (LADSPA_Data *)(input + pos));
		in->d->connect_port(in->h, audio_out, output + pos);
		in->d->run(in->h, chunk);
		pos += chunk;
	}
}

static void compare(const char *name, const float *a, const float *b, unsigned n)
{
	unsigned i;
	double maxe = 0, peak = 0, sumsq = 0, refsq = 0;
	unsigned maxi = 0;
	for (i = 0; i < n; ++i)
	{
		double e = fabs((double)a[i] - (double)b[i]);
		if (e > maxe) { maxe = e; maxi = i; }
		if (fabs((double)a[i]) > peak) peak = fabs((double)a[i]);
		sumsq += e * e;
		refsq += (double)a[i] * (double)a[i];
	}
	double rms = sqrt(sumsq / n);
	double ref = sqrt(refsq / n);
	double db = (rms > 0 && ref > 0) ? 20.0 * log10(rms / ref) : -999.0;
	double dbmax = (maxe > 0 && peak > 0) ? 20.0 * log10(maxe / peak) : -999.0;
	printf("%s: max abs %.6g at %u (%.1f dB rel peak %.4g), rms err %.6g (%.1f dB rel signal rms %.4g)\n",
	       name, maxe, maxi, dbmax, peak, rms, db, ref);
}

int main(int argc, char **argv)
{
	const char *dir_a, *dir_b;
	float *in = malloc(N * sizeof(float));
	float *oa = malloc(N * sizeof(float));
	float *ob = malloc(N * sizeof(float));
	float *oc = malloc(N * sizeof(float));
	const char *names[] = {"imp_1199", "mbeq_1197", "pitch_scale_1193", "pitch_scale_1194"};
	int k;

	if (argc < 3)
	{
		fprintf(stderr, "usage: %s dirA dirB\n", argv[0]);
		return 1;
	}
	dir_a = argv[1];
	dir_b = argv[2];
	fill_input(in, N);

	for (k = 0; k < 4; ++k)
	{
		char pa[512], pb[512];
		desc_fn fa, fb;
		Inst a, b, c;
		float ctrl[20];
		unsigned i;
		snprintf(pa, sizeof(pa), "%s/%s.so", dir_a, names[k]);
		snprintf(pb, sizeof(pb), "%s/%s.so", dir_b, names[k]);
		fa = load_desc(pa);
		fb = load_desc(pb);
		memset(ctrl, 0, sizeof(ctrl));
		if (k == 0)
		{
			ctrl[0] = 4; /* impulse id */
			ctrl[1] = 0;
			ctrl[2] = 0;
		}
		else if (k == 1)
		{
			for (i = 0; i < 15; ++i)
				ctrl[i] = (i % 2) ? 6.0f : -4.0f;
		}
		else
		{
			ctrl[0] = 1.25f;
		}
		a = make(fa, ctrl, 20);
		b = make(fb, ctrl, 20);
		c = make(fa, ctrl, 20);
		memset(oa, 0, N * sizeof(float));
		memset(ob, 0, N * sizeof(float));
		memset(oc, 0, N * sizeof(float));
		run(&a, in, oa, N);
		run(&b, in, ob, N);
		run(&c, in, oc, N);
		printf("%s ports=%lu id=%lu\n", names[k], a.d->PortCount, a.d->UniqueID);
		compare("  A vs B", oa, ob, N);
		compare("  A vs A rerun", oa, oc, N);
	}
	return 0;
}
