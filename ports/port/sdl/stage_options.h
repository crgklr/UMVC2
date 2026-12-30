#ifndef STAGE_OPTIONS_H
#define STAGE_OPTIONS_H

#include "naomi_host.h"
#include "port_session.h"
#include <string.h>

static inline int original_new_stages(void) {
    const char* value = config_get("new stages in original");
    return !value || strcmp(value, "off") != 0;
}

static inline int stage_choices(int rules, int installed) {
    return rules == RULE_ULTIMATE || original_new_stages() ? installed : 0;
}

#endif
