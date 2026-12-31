#ifndef HOME_SNAPSHOT_IMPL_H
#define HOME_SNAPSHOT_IMPL_H

#include "home_snapshot_lifecycle.h"

/* Bind once, before publishing service callbacks or installing hooks. */
int hb_home_snapshot_configure(home_snapshot_state_t *state,
                               void (*postpone_release)(void),
                               const char *(*registered_id)(uint32_t index));
int hb_home_plist_probes_install(void);
int hb_home_snapshot_validate_id(uint32_t snapshot_id);
int hb_home_snapshot_restore_now(uint32_t snapshot_id);
void hb_home_apply_pending_snapshot(void);
void hb_home_set_hidden(const char *id);    /* installed, but wanted off the Home Screen; 0 = none */
int hb_home_remove_icon(const char *id);    /* the same, on a running Home Screen */

#endif
