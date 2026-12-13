#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BmShieldEngine BmShieldEngine;

BmShieldEngine* bm_shield_create(void);
void bm_shield_destroy(BmShieldEngine* engine);
void bm_shield_add_rule(BmShieldEngine* engine, const char* rule_utf8);
bool bm_shield_should_block(const BmShieldEngine* engine, const char* host_utf8);

#ifdef __cplusplus
}
#endif
