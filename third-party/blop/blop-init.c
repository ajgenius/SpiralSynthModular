void _init(void);
void _fini(void);

__attribute__((constructor)) static void blop_load(void) { _init(); }
__attribute__((destructor)) static void blop_unload(void) { _fini(); }
