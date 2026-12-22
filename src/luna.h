#ifndef AG_LUNA_H
#define AG_LUNA_H

#include "state.h"

int ag_luna_init(void);
void ag_luna_shutdown(void);
void ag_luna_launch_app(AGState *st, const char *display_name, const char *const *ids, int id_count);

#endif /* AG_LUNA_H */
