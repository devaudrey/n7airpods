/* Stand-in for sdk/hb_extension.h, for panel_test.c: the service is a variable of the test. */
#ifndef HB_EXTENSION_H
#define HB_EXTENSION_H
#include <stdint.h>
#define hb_shared 0
int hb_extension_query(void *shared, uint32_t service_id, void **service);
#endif
