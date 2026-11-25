#include "wcreg2.h"
#include "wcl_compat.h"

void wcreg_callback( Widget w, XtCallbackProc fn, char *s )
{
    lui_register_callback(XtWidgetToApplicationContext(w), s, fn, NULL);
}

void wcreg_class( Widget w, void *class, char *s )
{
    lui_register_class(XtWidgetToApplicationContext(w), s, (WidgetClass)class);
}

void wcreg_action( Widget w, String name, XtActionProc proc )
{
    lui_register_action(XtWidgetToApplicationContext(w), name, proc);
}
