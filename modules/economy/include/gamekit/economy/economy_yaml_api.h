#pragma once
#include "economy_api.h"

#ifdef __cplusplus
extern "C" {
#endif
economy_error economy_load_template(economy_context*, const char* path);
#ifdef __cplusplus
}
#endif
