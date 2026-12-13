#pragma once
#include "equipment_api.h"

#ifdef __cplusplus
extern "C" {
#endif
int32_t gear_load_layout(gear_context*, const char* path);
int32_t gear_load_template(gear_context*, const char* path, const char* category);
#ifdef __cplusplus
}
#endif
