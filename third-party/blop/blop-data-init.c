void _init(void);

__attribute__((constructor)) static void blop_data_load(void) { _init(); }
