/* Unit tests for the conststr/m_bsearch based wcl_compat registries.
 *
 * No X display is needed: the registries themselves do not touch Xt, and the
 * callback converter only uses the string value passed to it.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <X11/Intrinsic.h>

#include "mls.h"
#include "m_tool.h"
#include "wcl_compat.h"

extern Boolean lui_cvt_string_to_callback(Display *dpy, XrmValue *args,
                                          Cardinal *num_args, XrmValue *from,
                                          XrmValue *to, XtPointer *data);

static void cb_one(Widget w, XtPointer closure, XtPointer call_data)
{
    (void)w; (void)closure; (void)call_data;
}

static void cb_two(Widget w, XtPointer closure, XtPointer call_data)
{
    (void)w; (void)closure; (void)call_data;
}

static XtCallbackRec *convert(const char *text)
{
    XrmValue from, to;
    XtCallbackRec *list = NULL;

    from.addr = (XPointer)text;
    from.size = (Cardinal)(strlen(text) + 1);
    to.addr = (XPointer)&list;
    to.size = (Cardinal)sizeof(list);
    assert(lui_cvt_string_to_callback(NULL, NULL, NULL, &from, &to, NULL) == True);
    return list;
}

static void test_classes(void)
{
    lui_register_class(NULL, "coreWidgetClass", coreWidgetClass);
    assert(lui_find_class(NULL, "coreWidgetClass") == coreWidgetClass);
    assert(lui_find_class(NULL, "COREWIDGETCLASS") == coreWidgetClass);

    /* Re-registering updates the value instead of adding a duplicate. */
    lui_register_class(NULL, "COREWIDGETCLASS", compositeWidgetClass);
    assert(lui_find_class(NULL, "corewidgetclass") == compositeWidgetClass);

    assert(lui_find_class(NULL, "doesNotExist") == NULL);
    /* A failed lookup must not intern the name. */
    assert(conststr_find_c("doesNotExist") == 0);
    printf("test_classes passed\n");
}

static void test_callbacks(void)
{
    XtCallbackRec *list;

    lui_register_callback(NULL, "LUA", cb_one, (XtPointer)0x1234);
    lui_register_callback(NULL, "Other", cb_two, NULL);

    list = convert("LUA(arg)");
    assert(list != NULL);
    assert(list[0].callback == cb_one);
    assert(list[0].closure != NULL);
    assert(strcmp((char *)list[0].closure, "arg") == 0);
    assert(list[1].callback == NULL);

    list = convert("LUA");
    assert(list != NULL);
    assert(list[0].callback == cb_one);
    assert(list[0].closure == (XtPointer)0x1234);
    assert(list[1].callback == NULL);

    /* Callback names are matched case-insensitively. */
    list = convert("other");
    assert(list != NULL);
    assert(list[0].callback == cb_two);

    /* Unknown callbacks produce no list. */
    assert(convert("notRegistered") == NULL);
    assert(conststr_find_c("notRegistered") == 0);

    /* Duplicate registration updates in place. */
    lui_register_callback(NULL, "lua", cb_two, NULL);
    list = convert("LUA");
    assert(list != NULL);
    assert(list[0].callback == cb_two);
    assert(list[0].closure == NULL);
    printf("test_callbacks passed\n");
}

static void test_widgets(void)
{
    lui_register_widget("mainwin", (Widget)0x1000);
    assert(lui_widget_by_name("mainwin") == (Widget)0x1000);
    assert(lui_widget_by_name("  mainwin  ") == (Widget)0x1000);

    /* Widget names stay case-sensitive, as before. */
    assert(lui_widget_by_name("MAINWIN") == NULL);
    assert(lui_widget_by_name("missing") == NULL);
    assert(conststr_find_c("missing") == 0);

    /* Duplicate registration updates in place. */
    lui_register_widget("mainwin", (Widget)0x2000);
    assert(lui_widget_by_name("mainwin") == (Widget)0x2000);

    /* No root widget was installed, so the root shortcuts return NULL. */
    assert(lui_widget_by_name(NULL) == NULL);
    assert(lui_widget_by_name(".") == NULL);
    printf("test_widgets passed\n");
}

int main(void)
{
    m_init();
    conststr_init();

    test_classes();
    test_callbacks();
    test_widgets();

    lui_wcl_shutdown();
    conststr_free();
    m_destruct();
    printf("All wcl_compat tests passed\n");
    return 0;
}
