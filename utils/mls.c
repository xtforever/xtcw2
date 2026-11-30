/*
 * XTCW MLS implementation.
 *
 * The actual implementation lives in the vendored upstream amalgamation
 * (third_party/mls/mls_full.h).  Keeping this as a separate translation unit
 * preserves the historic build layout: one mls.o, one MLS_DEBUG switch.
 */
#define MLS_FULL_IMPLEMENTATION
#include "mls_full.h"
