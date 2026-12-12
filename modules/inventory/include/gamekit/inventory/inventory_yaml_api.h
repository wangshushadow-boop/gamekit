#ifndef GAMEKIT_INVENTORY_YAML_API_H
#define GAMEKIT_INVENTORY_YAML_API_H

#include "inventory_api.h"

#ifdef __cplusplus
extern "C" {
#endif
inventory_error inventory_load_template(inventory_context* context, const char* path);
#ifdef __cplusplus
}
#endif
#endif
