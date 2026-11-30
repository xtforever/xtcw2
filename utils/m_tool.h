#ifndef XTCW_M_TOOL_H
#define XTCW_M_TOOL_H

/*
 * Compatibility header for the historic XTCW m_tool.h include name.
 *
 * The declarations now come from the vendored upstream m_tool.h inside
 * mls_full.h.  Do not add an M_TOOL_H guard here: the upstream header uses
 * that guard, and defining it early would hide the upstream declarations.
 */
#include "mls.h"

#endif /* XTCW_M_TOOL_H */
