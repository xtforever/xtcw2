#ifndef CONVERTERS_XFT_H
#define CONVERTERS_XFT_H

#ifndef XtRXftColor
#define XtRXftColor "XftColor"
#endif

#ifndef XtRXftFont
#define XtRXftFont "XftFont"
#endif

/*
 * Compatibility entry point for callers that used to install only the Xft
 * converters.  All xtcw type converters now live in converters.c and are
 * registered by converters_init(); this wrapper simply calls it.
 */
void converters_xft_init(void);

#endif
