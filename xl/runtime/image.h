#pragma once
#include "recomp.h"
typedef struct { u32 iat; const char *dll, *name; } rc_import;
extern const rc_import rc_imports[]; extern const u32 rc_import_count;
extern const u32 rc_image_base, rc_image_size, rc_image_entry;
