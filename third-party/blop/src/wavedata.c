/* Changed for SpiralSynthModular, December 2026: each load closes its
   folder and any library it does not use, streams at different sample rates
   share one set of samples, and Windows links the tables in. */

#ifndef BLOP_LINKED_WAVE
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <dlfcn.h>
#endif
#include <stdlib.h>
#include <string.h>
#include <ladspa.h>
#include <config.h>
#include "wavedata.h"

#ifdef BLOP_LINKED_WAVE
extern unsigned long first_sample_rate;
extern int blop_get_wave (Wavedata *, unsigned long);
#endif

#ifndef WAVEDATA_SUBDIR
#warning *** No wavedata subdir given, using default 'blop_files'
#define WAVEDATA_SUBDIR "blop_files"
#endif

/* The generated library keeps frequency limits for its first sample rate.
 * If a new stream opens before the previous one has closed, keep the sample
 * arrays shared and compute only the rate-dependent fields for this instance.
 * These are the calculations in wavedata_write, including both end tables. */
static int
wavedata_for_rate (Wavedata * w, unsigned long sample_rate)
{
	unsigned long i;
	const unsigned long count = w->table_count;
	Wavetable ** tables;
	Wavetable * local;

	if (count < 3 || sample_rate == 0)
		return -1;
	tables = calloc (count, sizeof (*tables));
	local = calloc (count, sizeof (*local));
	if (!tables || !local)
	{
		free (tables);
		free (local);
		return -1;
	}
	w->sample_rate = (LADSPA_Data) sample_rate;
	w->nyquist = w->sample_rate / 2.0f;
	for (i = 0; i < count; ++i)
	{
		Wavetable * t = &local[i];
		*t = *w->tables[i];
		tables[i] = t;
		t->min_frequency = i ? local[i - 1].max_frequency : 0.0f;
		t->max_frequency = i + 1 < count ? w->nyquist / (LADSPA_Data) t->harmonics : w->nyquist;
		t->phase_scale_factor = (LADSPA_Data) t->sample_count / w->sample_rate;
		t->range_scale_factor = 1.0f / (t->max_frequency - t->min_frequency);
	}
	w->tables = tables;
	w->local_tables = local;
	return 0;
}

static int
wavedata_open (Wavedata * w, void * handle,
               int (*get_data) (Wavedata *, unsigned long), unsigned long sample_rate)
{
	const unsigned long * first_rate;
	w->local_tables = NULL;
	if (get_data (w, sample_rate) == 0)
		return 0;
#ifdef BLOP_LINKED_WAVE
	(void) handle;
	first_rate = &first_sample_rate;
#else
	/* Other BLOP data libraries need not export wavegen's rate. */
	first_rate = dlsym (handle, "first_sample_rate");
#endif
	if (!sample_rate || !first_rate || !*first_rate || *first_rate == sample_rate ||
	    get_data (w, *first_rate) != 0)
		return -1;
	return wavedata_for_rate (w, sample_rate);
}

int
wavedata_load (Wavedata * w,
               const char * wdat_descriptor_name,
               unsigned long sample_rate)
{
#ifdef BLOP_LINKED_WAVE
	(void) wdat_descriptor_name;
	return wavedata_open (w, NULL, blop_get_wave, sample_rate);
#else
	const char * subdir = WAVEDATA_SUBDIR;
	char * ladspa_path;
	const char * start;
	const char * end;
	int extra;
	size_t subdirlen = strlen(WAVEDATA_SUBDIR);
	size_t length;
	size_t pathlen;
	char * path;
	char * filename;
	DIR * dp;
	struct dirent * ep;
	struct stat sb;
	void * handle;
	int (* desc_func)(Wavedata *, unsigned long);
	int retval = - 1;

/* Get LADPSA_PATH, if available */
	ladspa_path = getenv("LADSPA_PATH");
	if (!ladspa_path)
		ladspa_path = "/usr/lib/ladspa:/usr/local/lib/ladspa";

	start = ladspa_path;
	while (*start != '\0')
	{
		while (*start == ':')
			start++;

		end = start;
		while (*end != ':' && *end != '\0')
			end++;

		if (end - start > 0)
		{
			extra = (*(end - 1) == '/') ? 0 : 1;
			path = (char *) malloc (end - start + extra + subdirlen + 1 + 1);
			if (path)
			{
				strncpy (path, start, end - start);
				if (extra == 1)
					path[end - start] = '/';

				path[end - start + extra] = '\0';

				if (subdirlen > 0) {
					strncat(path, subdir, subdirlen);
					path[end - start + extra + subdirlen] = '/';
					path[end - start + extra + subdirlen + 1] = '\0';
				} else {
					path[end - start + extra + subdirlen] = '\0';
				}

				dp = opendir (path);
				if (dp)
				{
					pathlen = strlen (path);
					while ((ep = readdir (dp)))
					{
					/* Stat file to get type */
						length = pathlen + strlen (ep->d_name);
						filename = (char *) malloc (length + 1);
						if (filename)
						{
							strncpy (filename, path, pathlen);

							filename[pathlen] = '\0';
							filename = strncat (filename, ep->d_name, strlen (ep->d_name));
							filename[length] = '\0';

							if (!stat (filename, &sb))
							{
							/* We only want regular files */
								if (S_ISREG (sb.st_mode)) {
								/* Whew. Now see if we've got the right dll */
									handle = dlopen (filename, RTLD_NOW);

									if (handle) {
										desc_func = dlsym (handle, wdat_descriptor_name);

										if (desc_func) {
											closedir (dp);
											free (filename);
											free (path);
											retval = wavedata_open (w, handle, desc_func, sample_rate);
											if (retval == 0)
												w->data_handle = handle;
											else
												dlclose (handle);
											return retval;
										}
										dlclose (handle);
									}
								}
							}
							free (filename);
						}
					}
					closedir (dp);
				}
				free (path);
			}
		}
		start = end;
	}
	return retval;
#endif
}

/*
 * Close loaded wavedata
 */
void
wavedata_unload (Wavedata * w)
{
	if (w->local_tables)
	{
		free (w->tables);
		free (w->local_tables);
	}
#ifndef BLOP_LINKED_WAVE
	dlclose (w->data_handle);
#endif
}
