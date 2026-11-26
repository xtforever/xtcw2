/* Minimal LUI/Wcl compatibility layer.
 *
 * The LUI/commander path only needs a small subset of the legacy Wcl API:
 *   - string -> XtRCallback conversion (LUA(...) and registered names)
 *   - callback and action registries
 *   - class-name -> WidgetClass lookup
 *   - simple widget-name lookup
 *   - resource-type lookup for gui.get
 * Everything else (templates, resource files, MapAg, late binding) stays in
 * libwcl for legacy .ad applications.
 */
#ifndef XTCW_WCL_COMPAT_H
#define XTCW_WCL_COMPAT_H

#include <X11/Intrinsic.h>

#ifdef __cplusplus
extern "C" {
#endif

void lui_wcl_init(Widget root);
Widget lui_wcl_root(void);
void lui_wcl_shutdown(void);

void lui_register_class(XtAppContext app, const char *name, WidgetClass klass);
WidgetClass lui_find_class(XtAppContext app, const char *name);

void lui_register_callback(XtAppContext app, const char *name,
                           XtCallbackProc cb, XtPointer closure);
void lui_register_action(XtAppContext app, const char *name, XtActionProc proc);

void lui_register_widget(const char *name, Widget w);
Widget lui_widget_by_name(const char *name);

char *lui_get_resource_type(Widget w, const char *res_name);

#ifdef __cplusplus
}
#endif

#endif /* XTCW_WCL_COMPAT_H */
