#include "converters.h"

#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <X11/IntrinsicP.h>
#include <X11/StringDefs.h>
#include <X11/Xmu/Converters.h>
#include <X11/Xmu/Misc.h>
#include <X11/Xmu/SysUtil.h>
#include "converters-xft.h"
#include "strarray.h"
#include "mls.h"
#include <xtcw/CommonP.h>
#undef abs
#undef max
#undef min
#include <xtcw/Frame.h>
#include <xtcw/gridbox_compat.h>





/* String    to   Distance

   Xt Resource Converter to specify a number relative to screen size
   and screen resolution

   String: <Number><Unit>

   Number: see strtol() function

   Unit:  "pt", "mm", "cm", "in", "px"

   Valid Numbers:
   -30
   0x102
   0555
   100pt
   10cm
   200mm
   100px

  convert Pt to Int
    72pt == 1 inch

  convert mm to Int
    254mm == 1 inch

  convert Px to Int
     10000px == Root Screen Width
     100px   == 1% Root Screen Width



   example:
     172Pt ==   (DPI*172)/72
     -172Pt == -(DPI*172)/72


   To get current DPI:
     XGetDefault( dpy, "Xft", "dpi" );

   To get screen Width:
     XGetGeometry( dpy,DefaultRootWindow(dpy), ... )
*/

/* Round a double to the nearest int (half away from zero). */
static int dist_round(double v)
{
    return (int)(v >= 0.0 ? v + 0.5 : v - 0.5);
}

double converters_dpi_from_display(Display *dpy)
{
    char *s;
    long dpi;

    if (!dpy)
        return 96.0;
    s = XGetDefault(dpy, "Xft", "dpi");
    if (!s)
        return 96.0;
    dpi = strtol(s, NULL, 0);
    if (dpi < 1 || dpi > 100000)
        return 96.0;
    return (double)dpi;
}

double converters_dpi(Widget w)
{
    return converters_dpi_from_display(w ? XtDisplay(w) : NULL);
}

double converters_pt2px(Widget w, double pt)
{
    return pt * converters_dpi(w) / 72.0;
}

double converters_px2pt(Widget w, double px)
{
    return px * 72.0 / converters_dpi(w);
}

/* Parse a "Distance" specification ("10.5pt", "3mm", "1in", "20px" or a
 * bare pixel count) into whole pixels.  Returns 1 on success. */
int converters_distance_from_display(Display *dpy, const char *str, int *out)
{
    double num, px, dpi;
    char *endptr;
    int type = 0;
    int cnt;
    int len;
    unsigned width = 1024;

    if (!str || !out)
        return 0;
    len = (int)strlen(str);
    if (len <= 0)
        return 0;

    if (len > 2) {
        if (toupper((unsigned char)str[len - 2]) == 'P' &&
            toupper((unsigned char)str[len - 1]) == 'T')
            type = 1;
        else if (toupper((unsigned char)str[len - 2]) == 'C' &&
                 toupper((unsigned char)str[len - 1]) == 'M')
            type = 2;
        else if (toupper((unsigned char)str[len - 2]) == 'M' &&
                 toupper((unsigned char)str[len - 1]) == 'M')
            type = 3;
        else if (toupper((unsigned char)str[len - 2]) == 'P' &&
                 toupper((unsigned char)str[len - 1]) == 'X')
            type = 4;
        else if (toupper((unsigned char)str[len - 2]) == 'I' &&
                 toupper((unsigned char)str[len - 1]) == 'N')
            type = 5;
    }

    /* Integer-looking values keep strtol's base-0 syntax (0x.., 0..);
       decimal values are accepted for physical units (e.g. 10.5pt). */
    if (strchr(str, '.'))
        num = strtod(str, &endptr);
    else
        num = (double)strtol(str, &endptr, 0);
    cnt = (int)(endptr - str);

    switch (type) {
    case 0:
        if (*endptr != 0 && *endptr != ' ')
            return 0;
        break;
    case 1:
    case 2:
    case 3:
    case 4:
    case 5:
        if (cnt != len - 2)
            return 0;
        break;
    default:
        return 0;
    }

    dpi = converters_dpi_from_display(dpy);
    switch (type) {
    case 0:
        px = num;
        break;
    case 1:
        px = num * dpi / 72.0;
        break;
    case 2:
        px = num * dpi * 100.0 / 254.0;
        break;
    case 3:
        px = num * dpi * 10.0 / 254.0;
        break;
    case 4:
        if (dpy) {
            Window root;
            int x, y;
            unsigned height, borderw, depth;
            XGetGeometry(dpy, DefaultRootWindow(dpy), &root,
                         &x, &y, &width, &height, &borderw, &depth);
            if (width == 0)
                width = 1024;
        }
        px = num * width / 10000.0;
        break;
    case 5:
        px = num * dpi;
        break;
    default:
        return 0;
    }

    *out = dist_round(px);
    return 1;
}

int converters_distance_px(Widget w, const char *spec)
{
    int v = 0;
    if (!converters_distance_from_display(w ? XtDisplay(w) : NULL, spec, &v))
        return 0;
    return v;
}

/* ARGSUSED */
static  Boolean
_CvtStringToDistance(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    int px;

    if (!converters_distance_from_display(dpy, (String)fromVal->addr, &px)) {
        XtStringConversionWarning(fromVal->addr, XtRDistance);
        return False;
    }

    if (toVal->addr) {
        if (toVal->size < sizeof(int))
            return False;
        *((int *)toVal->addr) = px;
    } else {
        static int static_val;
        static_val = px;
        toVal->addr = (XPointer)&static_val;
    }
    toVal->size = sizeof(int);
    return True;
}

#define done(type, value)			\
{						\
  if (toVal->addr != NULL)			\
    {						\
      if (toVal->size < sizeof(type))		\
	{					\
	  toVal->size = sizeof(type);		\
	  return (False);			\
	}					\
      *(type *)(toVal->addr) = (value);		\
    }						\
  else						\
    {						\
      static type static_val;			\
						\
      static_val = (value);			\
      toVal->addr = (XPointer)&static_val;	\
    }						\
  toVal->size = sizeof(type);			\
  return (True);				\
}

static int repl_esc_char(int ch)
{
  char tab[] = { '\\', '\0', '\n', '\r', '\'', '"', '\x1a', '\t' };
  char rep[] = { '\\', '0', 'n', 'r', '\'', '"', 'Z', 't' };
  int i;
  for(i=0;i<sizeof rep; i++ )
    if( rep[i] == ch ) return tab[i];
  return ch;
}


/* ARGSUSED */
static  Boolean
_CvtStringToArrayChar(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    String      str = (String)fromVal->addr ;
    static int  cvtval;
    int cnt;
    char *endptr;

    if( str == 0 || strlen(str) == 0 ) {
	// error:
	XtStringConversionWarning(fromVal->addr, XtRDistance);
	return False ;
    }

    int escape=0;
    int m_array = m_create(strlen(str)+1,1);
    char ch;
    while( *str ) {
      ch = *str; str++;

      if( ch == '~' ) escape=1;
      else {
        if( escape ) { ch=repl_esc_char(ch); escape=0; }
        m_put( m_array, &ch );
      }
    }
    m_putc(m_array, 0);
    done( int, m_array );
}

/* ARGSUSED */
static  Boolean
_CvtStringToArrayInt(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    String      str = (String)fromVal->addr ;

    if( str == 0 || strlen(str) == 0 ) {
    error:
	XtStringConversionWarning(fromVal->addr, XtRArrayInt);
	return False ;
    }

    int m_array = m_create(10,sizeof(int));
    char *s=str,*e;
    int val;
    while(*s) {
      while(*s && !isdigit(*s) && *s != '-') s++;
      if(!*s) break;
      val = strtol( s, &e, 0 );
      if( e == s ) break;
      m_put( m_array, &val );
      s=e;
    }

    done( int, m_array );
}

/* ARGSUSED */
static  Boolean
_CvtStringToQVar(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    String      str = (String)fromVal->addr ;

    if( str == 0 || strlen(str) == 0 ) {
    error:
	XtStringConversionWarning(fromVal->addr, XtRArrayInt);
	return False ;
    }

    int qvar = XrmStringToQuark( str );

    done( int, qvar );
}



#define string_done(value)			\
{						\
  if (toVal->addr != NULL)			\
    {						\
      if (toVal->size < size)			\
	{					\
	  toVal->size = size;			\
	  return (False);			\
	}					\
      strcpy((char *)toVal->addr, (value));	\
    }						\
  else						\
    toVal->addr = (XPointer)(value);		\
  toVal->size = size;				\
  return (True);				\
}

/* int to Anesthetic */
/* ARGSUSED */
static  Boolean
_CvtIntToAnesthetic(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
  static char *Anesthetic_names[] = { "Ag ", "Hal", "Enf", "Iso", "Des", "Sev" };
  int anesthetic_number = *(int *)fromVal->addr ;

  if( anesthetic_number > XtNumber(Anesthetic_names) ||
      anesthetic_number < 0 ) anesthetic_number = 0;

  Cardinal size = 4;
  string_done( Anesthetic_names[anesthetic_number] );
}

/* ArrayInt to String */
/* ARGSUSED */
static  Boolean
_CvtArrayIntToString(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    int i,p;
    static int buf = 0;
    if( !buf ) buf = m_create(100,1);
    int m = *(int *)fromVal->addr;
    m_clear(buf);
    p = 0;
    for(i=0;i<m_len(m);i++) {
        s_printf( buf, p, "%d ", INT(m,i) );
        p = m_len(buf)-1;
    }
    Cardinal size = m_len(buf);
    string_done( m_buf(buf) );
}

/* ArrayInt to String */
/* ARGSUSED */
static  Boolean
_CvtArrayCharToString(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    Cardinal size;
    static char *s = "ArrayCharToString conversion error";
    int m = *(int *)fromVal->addr;
    if( m ) {
        size = m_len(m);
        string_done( m_buf(m) );
    }
    else {
        size = strlen(s)+1;
        string_done( s );
    }
}

/* Distance to String */
/* ARGSUSED */
static  Boolean
_CvtDistanceToString(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    Cardinal size;
    static char *s = "DistanceToString conversion error";
    static char buf[60];
    int m = *(int *)fromVal->addr;
    size = sprintf( buf, "%d", m ) +1;
    string_done( buf );
}


/* ARGSUSED */
static  Boolean
_CvtStringToStringMArray(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    String      str = (String)fromVal->addr ;

    if( str == 0 || strlen(str) == 0 ) {
    error:
	XtStringConversionWarning(fromVal->addr, XtRString);
	return False ;
    }

    int m_array = s_split(0,str, ',', 1 );
    done( int, m_array );
}


static inline char *m2s(int m, int p)
{
    if( m <= 0 ) { WARN("List %d not found", m); return ""; }
    if( p >= m_len(m) ) {
        WARN("Item %d in List %d Size=%d not found", p, m, m_len(m)); return "";
    }
    char **s = mls(m,p);
    return *s;
}

/* ARGSUSED */
static  Boolean
_CvtStringMArrayToString(dpy, args, num_args, fromVal, toVal, data)
    Display     *dpy ;
    XrmValuePtr args;           /* unused */
    Cardinal    *num_args;      /* unused */
    XrmValuePtr fromVal;
    XrmValuePtr toVal;
    XtPointer   *data ;
{
    static int buf_m = 0;
    if( buf_m == 0 ) buf_m = m_create(100,1);
    int strlist_m = *(int*)fromVal->addr ;
    int i;

    if( strlist_m == 0 ) {
    error:
	XtStringConversionWarning(fromVal->addr, XtRStringMArray);
	return False ;
    }

    m_clear(buf_m);
    if( m_len(strlist_m) == 0 ) m_putc(buf_m, 0);
    else {
        s_app1(buf_m, m2s(strlist_m, 0));
        for(i=1;i<m_len(strlist_m);i++) {
            s_app( buf_m, ",", m2s(strlist_m,i),NULL );
        }
    }

    Cardinal size;
    size = m_len(buf_m);
    string_done(m_buf(buf_m));
}

/* ---- converters-xft.c ---- */
#include "converters-xft.h"

#include <stdlib.h>
#include <X11/Xlib.h>
#include <X11/StringDefs.h>
#include <X11/IntrinsicP.h>
#include <X11/xpm.h>
#include <X11/Xft/Xft.h>
#include <X11/Xmu/Converters.h>
#include "mls.h"
#include "xutil.h"

static XtConvertArgRec xftColorConvertArgs[] = {
    {XtWidgetBaseOffset, (XtPointer)XtOffsetOf(WidgetRec, core.screen),
     sizeof(Screen *)},
    {XtWidgetBaseOffset, (XtPointer)XtOffsetOf(WidgetRec, core.colormap),
     sizeof(Colormap)}
};

#define	donestr(type, value, tstr) \
	{							\
	    if (toVal->addr != NULL) {				\
		if (toVal->size < sizeof(type)) {		\
		    toVal->size = sizeof(type);			\
		    XtDisplayStringConversionWarning(dpy, 	\
			(char*) fromVal->addr, tstr);		\
		    return False;				\
		}						\
		*(type*)(toVal->addr) = (value);		\
	    }							\
	    else {						\
		static type static_val;				\
		static_val = (value);				\
		toVal->addr = (XPointer)&static_val;		\
	    }							\
	    toVal->size = sizeof(type);				\
	    return True;					\
	}

static void
XmuFreeXftColor (XtAppContext app, XrmValuePtr toVal, XtPointer closure,
		 XrmValuePtr args, Cardinal *num_args)
{
    Screen	*screen;
    Colormap	colormap;
    XftColor	*color;

    if (*num_args != 2)
    {
	XtAppErrorMsg (app,
		       "freeXftColor", "wrongParameters",
		       "XtToolkitError",
		       "Freeing an XftColor requires screen and colormap arguments",
		       (String *) NULL, (Cardinal *)NULL);
	return;
    }

    screen = *((Screen **) args[0].addr);
    colormap = *((Colormap *) args[1].addr);
    color = (XftColor *) toVal->addr;
    XftColorFree (DisplayOfScreen (screen),
		  DefaultVisual (DisplayOfScreen (screen),
				 XScreenNumberOfScreen (screen)),
		  colormap, color);
}

static Boolean
XmuCvtStringToXftColor(Display *dpy,
		       XrmValue *args, Cardinal *num_args,
		       XrmValue *fromVal, XrmValue *toVal,
		       XtPointer *converter_data)
{
    char	    *spec;
    XRenderColor    renderColor;
    XftColor	    xftColor;
    Screen	    *screen;
    Colormap	    colormap;

    if (*num_args != 2)
    {
	XtAppErrorMsg (XtDisplayToApplicationContext (dpy),
		       "cvtStringToXftColor", "wrongParameters",
		       "XtToolkitError",
		       "String to render color conversion needs screen and colormap arguments",
		       (String *) NULL, (Cardinal *)NULL);
	return False;
    }

    screen = *((Screen **) args[0].addr);
    colormap = *((Colormap *) args[1].addr);

    spec = (char *) fromVal->addr;
    if (strcasecmp (spec, XtDefaultForeground) == 0)
    {
	renderColor.red = 0;
	renderColor.green = 0;
	renderColor.blue = 0;
	renderColor.alpha = 0xffff;
    }
    else if (strcasecmp (spec, XtDefaultBackground) == 0)
    {
	renderColor.red = 0xffff;
	renderColor.green = 0xffff;
	renderColor.blue = 0xffff;
	renderColor.alpha = 0xffff;
    }
    else if (!XRenderParseColor (dpy, spec, &renderColor))
	return False;
    if (!XftColorAllocValue (dpy,
			     DefaultVisual (dpy,
					    XScreenNumberOfScreen (screen)),
			     colormap,
			     &renderColor,
			     &xftColor))
	return False;

    donestr (XftColor, xftColor, XtRXftColor);
}

static void
XmuFreeXftFont (XtAppContext app, XrmValuePtr toVal, XtPointer closure,
		XrmValuePtr args, Cardinal *num_args)
{
    Screen  *screen;
    XftFont *font;

    if (*num_args != 1)
    {
	XtAppErrorMsg (app,
		       "freeXftFont", "wrongParameters",
		       "XtToolkitError",
		       "Freeing an XftFont requires screen argument",
		       (String *) NULL, (Cardinal *)NULL);
	return;
    }

    screen = *((Screen **) args[0].addr);
    font = *((XftFont **) toVal->addr);
    if (font)
	XftFontClose (DisplayOfScreen (screen), font);
}

static Boolean
XmuCvtStringToXftFont(Display *dpy,
		      XrmValue *args, Cardinal *num_args,
		      XrmValue *fromVal, XrmValue *toVal,
		      XtPointer *converter_data)
{
    char    *name;
    XftFont *font;
    Screen  *screen;

    if (*num_args != 1)
    {
	XtAppErrorMsg (XtDisplayToApplicationContext (dpy),
		       "cvtStringToXftFont", "wrongParameters",
		       "XtToolkitError",
		       "String to XftFont conversion needs screen argument",
		       (String *) NULL, (Cardinal *)NULL);
	return False;
    }

    screen = *((Screen **) args[0].addr);
    name = (char *) fromVal->addr;

    printf("xft converter %s\n", name );

    font = XftFontOpenName(
                           dpy,
                           XScreenNumberOfScreen (screen),
                           name );
    /*
    font = xft_fontopen (dpy,
                         XScreenNumberOfScreen (screen),
                         name, False, 0);
    */
    if (font)
    {
	donestr (XftFont *, font, XtRXftFont);
    }
    XtDisplayStringConversionWarning(dpy, (char *) fromVal->addr, XtRXftFont);
    return False;
}

static XtConvertArgRec xftFontConvertArgs[] = {
    {XtWidgetBaseOffset, (XtPointer)XtOffsetOf(WidgetRec, core.screen),
     sizeof(Screen *)},
};

static void CvtStringToPixmap(
    XrmValue*           args,
    Cardinal*           num_args,
    XrmValuePtr         fromVal,
    XrmValuePtr         toVal
    )
{
    static Pixmap	pmap;
    Pixmap shapemask;
    char *name = (char *)fromVal->addr;
    Screen *screen;
    Display *dpy;

    TRACE(1,"convert STRING to PIXMAP\n");

    if (*num_args != 1)
     XtErrorMsg("wrongParameters","cvtStringToPixmap","XtToolkitError",
             "String to pixmap conversion needs screen argument",
              (String *)NULL, (Cardinal *)NULL);

    if (strcmp(name, "None") == 0) {
        pmap = None;
    } else {
	screen = *((Screen **) args[0].addr);
	dpy = DisplayOfScreen(screen);

	int status = XpmReadFileToPixmap(dpy, RootWindowOfScreen(screen), name, &pmap, &shapemask, NULL);
        if (status != XpmSuccess) {
            fprintf(stderr, "File: '%s' XpmError: %s\n", name, XpmGetErrorString(status));
            return;
        }

    }

    (*toVal).size = sizeof(Pixmap);
    (*toVal).addr = (XPointer) &pmap ;
}

static XtConvertArgRec scrnConvertArg[] = {
  {XtBaseOffset, (XtPointer) XtOffset(Widget, core.screen),
   sizeof(Screen *)}
};

static void register_xft_converters(void)
{
  static Boolean first_time = True;

  if (first_time == False)
    return;

  first_time = False;

  XtAddConverter( XtRString, XtRPixmap, CvtStringToPixmap,
		    scrnConvertArg, XtNumber(scrnConvertArg));

  XtSetTypeConverter (XtRString, XtRXftColor,
		      XmuCvtStringToXftColor,
		      xftColorConvertArgs, XtNumber(xftColorConvertArgs),
		      XtCacheByDisplay, XmuFreeXftColor);

  XtSetTypeConverter (XtRString, XtRXftFont,
		      XmuCvtStringToXftFont,
		      xftFontConvertArgs, XtNumber(xftFontConvertArgs),
		      XtCacheByDisplay, XmuFreeXftFont);
}

/* ---- strarray.c ---- */
#include <stdio.h>
#include <X11/IntrinsicP.h>
#include <X11/StringDefs.h>
#include "converters.h"


Boolean cvtStringToStringArray(display, args, num_args, from, to,
			       converter_data)
    Display *display;
    XrmValuePtr args;
    Cardinal *num_args;
    XrmValuePtr from;
    XrmValuePtr to;
    XtPointer *converter_data;
{
    String t, s;
    StringArray a = NULL;
    Cardinal i;
    char delim;

    if (*num_args != 0)
	XtAppErrorMsg(XtDisplayToApplicationContext(display),
		      "cvtStringToStringArray", "wrongParameters",
		      "XtToolkitError",
		      "String to StringArray conversion needs no arguments",
		      (String*) NULL, (Cardinal*) NULL);

    delim = ((String) from->addr)[0];
    s = XtNewString((String) from->addr + 1);
    i = 0;
    while (s && *s) {
	t = strchr(s, delim);
        if (t) *t = '\0';
	a = (StringArray) XtRealloc((String) a, (i + 1) * sizeof(*a));
	a[i] = s;
	i++;
        s = t ? t + 1 : NULL;
    }
    a = (StringArray) XtRealloc((String) a, (i + 1) * sizeof(*a));
    a[i] = NULL;
    done_bert(StringArray, a);
}


StringArray newStringArray(a)
    StringArray a;
{
    Cardinal n, i;
    StringArray s;

    if (!a) return NULL;
    for (s = a, n = 0; s[n]; n++) ;
    s = (StringArray) XtMalloc((n + 1) * sizeof(*s));
    for (i = 0; i < n; i++) s[i] = XtNewString(a[i]);
    s[n] = NULL;
    return s;
}


void freeStringArray(a)
    StringArray a;
{
    Cardinal i;

    if (!a) return;
    for (i = 0; a[i]; i++) XtFree(a[i]);
    XtFree((String) a);
}

/* ---- str2color.c ---- */
/*
 * cvtStringToColor
 *
 * resource converter from String to Pixel (Color), using the XCC
 * colormap.
 *
 * The converter must have two arguments: the colormap and the XCC pointer.
 *
 * Author: Bert Bos <bert@let.rug.nl>
 * Version: 1.1
 * Date: 13 Sep 1995
 */

#include <X11/IntrinsicP.h>
#include <X11/StringDefs.h>
#include "converters.h"
#include "XCC.h"
#include <assert.h>


/* cvtStringToColor -- convert a string to closest color with XCC */
Boolean cvtStringToColor(dpy, args, num_args, from, to, converter_data)
    Display *dpy;
    XrmValue *args;
    Cardinal *num_args;
    XrmValue *from;
    XrmValue *to;
    XtPointer *converter_data;
{
    String s = (String) from->addr;
    Colormap* cmap = (Colormap*) args[0].addr;
    XCC *xcc = (XCC*) args[1].addr;
    XColor color;
    Pixel result;

    if (*num_args != 2)
	XtAppErrorMsg
	    (XtDisplayToApplicationContext(dpy),
	     "cvtStringToColor", "wrongParameters", "XtToolkitError",
	     "String to Color conversion needs two arguments",
	     (String*) NULL, (Cardinal*) NULL);
    assert(args[0].size == sizeof(Colormap));
    assert(args[1].size == sizeof(XCC));
    assert(! *xcc || (*cmap == XCCGetColormap(*xcc)));
    if (strcmp(s, XtDefaultForeground) == 0)
        color.red = color.green = color.blue = 0;
    else if (strcmp(s, XtDefaultBackground) == 0)
        color.red = color.green = color.blue = 65535;
    else if (! XParseColor(dpy, *cmap, s, &color)) {
	XtDisplayStringConversionWarning(dpy, XtRString, "Color");
        done_bert(Pixel, 0);
    }
    if (*xcc)
	result = XCCGetPixel(*xcc, color.red, color.green, color.blue);
    else if (XAllocColor(dpy, *cmap, &color))
	result = color.pixel;
    else
	XtDisplayStringConversionWarning(dpy, XtRString, "Color");
    done_bert(Pixel, result);
}

/* ---- icon.c ---- */
#ifndef NO_XPM
/*
Version 1.2	Added cvtIconDestructor
Version 1.1	Fixed valuemask, now works for XPM versions 3.0-3.4
Version 1.0	Dec '93

The converter from String to Icon knows about a few preloaded icons:
FATAL, ERROR, WARNING, QUESTION, INFO, emptysquare, filledsquare,
emptydiamond, filleddiamond and none. Other names are assumed to be
names of files in XPM format.

An Icon is a combination of a Pixmap and a mask. The mask is
constructed from the pixels that are marked `none' (i.e.,
`transparent') in the XPM data. The other pixels end up in the icon's
pixmap. The actual colors depend on many factors, but the XPM format
offers a way of defining `dynamic' colors, i.e., colors that are
chosen at run time instead of by the icon's designer. The designer can
assign symbolic names to colors, such as `foreground' or `shadow'. The
application can then replace the symbolic names with actual colors
when the icon is loaded.

The type converter tries to automate this process. When an icon is
loaded, the function looks for symbolic color names that match
resources of the widget into which the icon isloaded. E.g., if the
icon has a symbolic color `mainColor' and the widget has resource of
the same name, the value of the resource will be used as the actual
color for the icon.

In this way, icons can be created that fit the widget, whatever the
colors of that widget.

Good symbolic names to use are `background' (defined in every widget),
`foreground' (defined e.g., in |XfwfLabel|), `topShadowColor' and
`bottomShadowColor' (defined in |XfwfFrame|).

The implementation is as follows: the pixmap for the icon actually has
to be created twice; once to get the list of symbolic colors and again
with the replacement colors. When the XPM data is not preloaded, it is
read from a file. The data is converted to an icon, converted back,
and then again converted to an icon with new colors.

The converter is passed one extra argument: the widget that the icon
is loaded into. It must be in |args[0].addr|.

The table of colors to override is set to a fixed size of 20. This
should be enough for most applications: how many widgets have more
than 20 color resources?

*/

#include <stdio.h>				/* For debugging only */
#include <unistd.h>
#include <stdlib.h>
#include <assert.h>				/* For debugging only */

#include <X11/IntrinsicP.h>
#include <X11/StringDefs.h>
#include "converters.h"
#include "XPM/FATAL.pm"
#include "XPM/ERROR.pm"
#include "XPM/WARNING.pm"
#include "XPM/QUESTION.pm"
#include "XPM/INFO.pm"
#include "XPM/square0.pm"
#include "XPM/square1.pm"
#include "XPM/diamond0.pm"
#include "XPM/diamond1.pm"

#define MAXCOLORSYM  20



/* Here are the quarks for the built-in icons names. */

static XrmQuark filleddiamondq, emptydiamondq, filledsquareq, emptysquareq,
    QUESTIONq, FATALq, ERRORq, WARNINGq, INFOq, noneq;

static Boolean initialized = False;



/* This function initializes the quarks. */

static void init_icon_quarks()
{
    filleddiamondq = XrmPermStringToQuark("filleddiamond");
    emptydiamondq = XrmPermStringToQuark("emptydiamond");
    filledsquareq = XrmPermStringToQuark("filledsquare");
    emptysquareq = XrmPermStringToQuark("emptysquare");
    QUESTIONq = XrmPermStringToQuark("QUESTION");
    FATALq = XrmPermStringToQuark("FATAL");
    ERRORq = XrmPermStringToQuark("ERROR");
    WARNINGq = XrmPermStringToQuark("WARNING");
    INFOq = XrmPermStringToQuark("INFO");
    noneq = XrmPermStringToQuark("none");
    initialized = True;
}


/* The function |file_to_icon| is called by the type converter
|cvtStringToIcon|.  It reads a file in XPM format and prints error
messages in case of failure.  Of the XPM attributes, only the color
symbols are retained. */

static void file_to_icon(dpy, file, icon)
    Display *dpy;
    String file;
    Icon *icon;
{
    Cardinal one = 1;
    int status;
    char *filename;

#ifdef XpmReturnInfos
    icon->attributes.valuemask |= XpmReturnInfos;
#else
    icon->attributes.valuemask |= XpmSize;	/* XPM version 3.3 only */
#endif
    icon->mask = None;

        /*
         * Look for file and file.pm, if that fails, use
         * env. var. FWFPIXMAPS as a search pattern. If there
         * is no such env. var, use XFILESEARCHPATH.
         * (See XtResolvePathname)
         * Substitutions:
         * %N = file
         * %T = "pixmap"
         * %S = ".pm"
         */
    if (! (filename = XtResolvePathname
           (dpy, "pixmap", file, ".pm", "%N:%N%S", NULL, 0, NULL))
        && ! (filename = XtResolvePathname
              (dpy, "pixmap", file, ".pm", getenv("FWFPIXMAPS"),
               NULL, 0, NULL))) {
	XtAppWarningMsg
	    (XtDisplayToApplicationContext(dpy), "cvtStringToIcon",
	     "fileError", "XtToolkitError", "Pixmap file not found: \"%s\"",
	     (XtPointer) &file, &one);
	icon->pixmap = icon->mask = None;
        return;
    }
    status = XpmReadFileToPixmap(dpy, DefaultRootWindow(dpy), filename,
				 &icon->pixmap, &icon->mask,
				 &icon->attributes);
    switch (status) {
    case XpmOpenFailed:
    case XpmFileInvalid:
    case XpmNoMemory:
	XtAppWarningMsg
	    (XtDisplayToApplicationContext(dpy), "cvtStringToIcon",
	     "fileError", "XtToolkitError", "Failed to create icon \"%s\"",
	     (XtPointer) &file, &one);
	icon->pixmap = icon->mask = None;
	break;
    case XpmColorError:
    case XpmColorFailed:
	XtAppWarningMsg
	    (XtDisplayToApplicationContext(dpy), "cvtStringToIcon",
	     "allocColor", "XtToolkitError",
	     "Could not get (all) colors for image \"%s\"",
	     (XtPointer) &file, &one);
	break;
    case XpmSuccess:
	; /* skip */
    }
    XtFree(filename);
}


/* The function |data_to_icon| is also called by the type converter
|cvtStringToIcon|.  It converts data in XPM format and prints error
messages in case of failure.  Of the XPM attributes, only the color
symbols are retained. */

static void data_to_icon(dpy, data, icon)
    Display *dpy;
    String *data;
    Icon *icon;
{
    int status;

#ifdef XpmReturnInfos
    icon->attributes.valuemask |= XpmReturnInfos;
#else
    icon->attributes.valuemask |= XpmSize;	/* XPM version 3.3 only */
#endif
    icon->mask = None;
    status = XpmCreatePixmapFromData(dpy, DefaultRootWindow(dpy), data,
				     &icon->pixmap, &icon->mask,
				     &icon->attributes);
    switch (status) {
    case XpmOpenFailed:
    case XpmFileInvalid:
    case XpmNoMemory:
	XtAppWarningMsg
	    (XtDisplayToApplicationContext(dpy), "cvtStringToIcon",
	     "fileError", "XtToolkitError", "Failed to create an icon",
	     NULL, NULL);
	icon->pixmap = icon->mask = None;
	break;
    case XpmColorError:
    case XpmColorFailed:
	XtAppWarningMsg
	    (XtDisplayToApplicationContext(dpy), "cvtStringToIcon",
	     "allocColor", "XtToolkitError",
	     "Could not get (all) colors for some icon", NULL, NULL);
	break;
    case XpmSuccess:
	; /* skip */
    }
}


/* The function |build_colortable| is also called from
|cvtStringToIcon|. It looks through all the resources for resources that
specify a color (|Pixel|). All such resources and their values are
entered in the table.

To get at the resource value, the |resource_offset| (an unsigned int)
must be added to the base address of the widget. The widget pointer is
first converted to an unsigned long, tehn the offset is added to it and
the result is converted back to a pointer, in this case a pointer to a
|Pixel|. */

static void build_colortable(self, table, size, n)
    Widget self;
    XpmColorSymbol *table;
    Cardinal size;
    Cardinal *n;
{
    Cardinal nres, i;
    XtResourceList res;

    /* fprintf(stderr, "build_colortable for %s\n", XtName(self)); */
    *n = 0;
    XtGetResourceList(XtClass(self), &res, &nres);
    for (i = 0; i < nres; i++)
	if (strcmp(res[i].resource_type, XtRPixel) == 0 && *n < size) {
	    table[*n].name = res[i].resource_name;
	    table[*n].value = NULL;
	    table[*n].pixel =
		* (Pixel*) ((unsigned long) self + res[i].resource_offset);
	    /*
	      fprintf(stderr, "  %s [%ld]\n", table[*n].name, table[*n].pixel);
	      */
	    (*n)++;
	}
}



/*
 * Actually, the XCC argument is not used, since we can't force the
 * XPM code to allocate colors through XCCGetPixel.
 * We only assert that the colormap in the XCC is the same as the
 * one passed explicitly.
 */
Boolean cvtStringToIcon(dpy, args, num_args, from, to, converter_data)
    Display *dpy;
    XrmValue *args;
    Cardinal *num_args;
    XrmValue *from;
    XrmValue *to;
    XtPointer *converter_data;
{
    static XpmColorSymbol table[MAXCOLORSYM];
    Cardinal n;
    // String *data;
    String s = (String) from->addr;
    Widget self = (Widget) args[0].addr;
    Colormap* cmap = (Colormap*) args[1].addr;
    XCC *xcc = (XCC*) args[2].addr;
    Icon *view;
    XrmQuark q;

    if (! initialized) init_icon_quarks();

    if (*num_args != 3)
	XtAppErrorMsg
	    (XtDisplayToApplicationContext(dpy),
	     "cvtStringToIcon", "wrongParameters", "XtToolkitError",
	     "String to Icon conversion needs three arguments: \
a widget, a colormap and an XCC",
	     (String*) NULL, (Cardinal*) NULL);

    assert(dpy == XtDisplay(self));
    assert(args[1].size == sizeof(Colormap));
    assert(args[2].size == sizeof(XCC));
    assert(! *xcc || (*cmap == XCCGetColormap(*xcc)));

    view = (Icon*) XtMalloc(sizeof(*view));

    /*
     * Build a color translation table
     */
    build_colortable(self, table, XtNumber(table), &n);
    view->attributes.colorsymbols = table;
    view->attributes.numsymbols = n;
    view->attributes.colormap = *cmap;
    view->attributes.valuemask = XpmColorSymbols|XpmColormap;

    /*
     * Create the icon, from built-in data or from file
     */
    q = XrmStringToQuark(s);
    if (q == filleddiamondq) data_to_icon(dpy, diamond1, view);
    else if (q == emptydiamondq) data_to_icon(dpy, diamond0, view);
    else if (q == filledsquareq) data_to_icon(dpy, square1, view);
    else if (q == emptysquareq) data_to_icon(dpy, square0, view);
    else if (q == QUESTIONq) data_to_icon(dpy, QUESTION, view);
    else if (q == FATALq) data_to_icon(dpy, FATAL, view);
    else if (q == ERRORq) data_to_icon(dpy, ERROR, view);
    else if (q == WARNINGq) data_to_icon(dpy, WARNING, view);
    else if (q == INFOq) data_to_icon(dpy, INFO, view);
    else if (q == noneq) {XtFree((String)view); done_bert(Icon*, NULL);}
    else file_to_icon(dpy, s, view);

    done_bert(Icon*, view);
}


void cvtIconDestructor(app, to, converter_data, args, num_args)
    XtAppContext app;
    XrmValue *to;
    XtPointer converter_data;
    XrmValue *args;
    Cardinal *num_args;
{
    Icon* icon = *((Icon **) to->addr);
    Widget self = (Widget) args[0].addr;

    if (*num_args != 3)
	XtAppErrorMsg
	    (XtDisplayToApplicationContext(XtDisplay(self)),
	     "cvtIconDestructor", "wrongParameters", "XtToolkitError",
	     "Icon destructor needs three arguments: \
a widget, a colormap and an XCC",
	     (String*) NULL, (Cardinal*) NULL);

#if 0
    fprintf(stderr, "cvtIconDesctructor: removing icon for widget %s\n",
	    XtName(self));
#endif

    XFreePixmap(XtDisplay(self), icon->pixmap);
    XFreePixmap(XtDisplay(self), icon->mask);
}

#endif /* NO_XPM */

/* ---- StrToPmap.c ---- */
#ifndef lint
// static char rcsid[] = "$ StrToPmap.c <thoth>, what a hack $";
#endif /* lint */

/*

   This resource converter assumes the default visual.

   You can change this by setting the integer variable
   Xfwf_StringToPixmap_AssumeDefaultVisual to 0.

   This will activate code that exercises a bug in the AsciiText Widget.

   It will likely exercise similar bugs in any widget that uses a
   GetValuesHook to let GetValues requests access members of
   subwidgets because these subwidgets aren't created when the
   converter is called to process app-defaults.

   Widgets with different visuals are rare enough to justify the
   default behavior of assuming the default visual.

*/

#include	<X11/IntrinsicP.h>
#include	<X11/StringDefs.h>
#include	<X11/Xmu/CharSet.h>
#include	<X11/CoreP.h>
#include	<X11/Shell.h>	/* XtNvisual */
#include <sys/param.h>		/* get MAXPATHLEN if possible */
#include <stdlib.h>		/* for malloc definitions */
#include <stdio.h>

#ifndef MAXPATHLEN
#define MAXPATHLEN 256
#endif

#include "converters.h"

#ifndef NO_XPM

#include <X11/xpm.h>

#if 0
#define PIXMAPFILEPATHCACHE (cache->string_to_pixmap.pixmapFilePath)
#else
static char	** PIXMAPFILEPATHCACHE = NULL;
#endif


/*
 * split_path_string - split a colon-separated list into its constituent
 * parts; to release, free list[0] and list.
 */
static char **split_path_string (src)
    register char *src;
{
    int nelems = 1;
    register char *dst;
    char **elemlist, **elem;

    /* count the number of elements */
    for (dst = src; *dst; dst++) if (*dst == ':') nelems++;

    /* get memory for everything */
    dst = (char *) malloc (dst - src + 1);
    if (!dst) return NULL;
    elemlist = (char **) calloc ((nelems + 1), sizeof (char *));
    if (!elemlist) {
	free (dst);
	return NULL;
    }

    /* copy to new list and walk up nulling colons and setting list pointers */
    strcpy (dst, src);
    for (elem = elemlist, src = dst; *src; src++) {
	if (*src == ':') {
	    *elem++ = dst;
	    *src = '\0';
	    dst = src + 1;
	}
    }
    *elem = dst;

    return elemlist;
}

#if 0
void _XmuStringToPixmapInitCache (c)
    register XmuCvtCache *c;
{
    c->string_to_pixmap.pixmapFilePath = NULL;
}

void _XmuStringToPixmapFreeCache (c)
    register XmuCvtCache *c;
{
    if (c->string_to_pixmap.pixmapFilePath) {
	if (c->string_to_pixmap.pixmapFilePath[0])
	  free (c->string_to_pixmap.pixmapFilePath[0]);
	free ((char *) (c->string_to_pixmap.pixmapFilePath));
    }
}
#endif

/*
 * XmuLocatePixmapFile - read a pixmap file using the normal defaults
 */

int XfwfLocatePixmapFile (screen, colormap, visual, name,
			  rval, mask,
			  name_ret, widthp, heightp,
			  pixels, npixels)
     Screen	*screen;
     Colormap	colormap;
     Visual	*visual;
     char *name;
     Pixmap	*rval, *mask;	/* RETURN */
     char **name_ret;		/* RETURN */
     int *widthp, *heightp;	/* RETURN */
     Pixel	**pixels;	/* RETURN */
     unsigned	*npixels;
{
  Display *dpy = DisplayOfScreen (screen);
  Window root = RootWindowOfScreen (screen);
  Bool try_plain_name = True;
/*  XmuCvtCache *cache = _XmuCCLookupDisplay (dpy); */
  char **file_paths;
  char filename[MAXPATHLEN];
  int i;
  int	status;
  char **split_path_string();


  /*
   * look in cache for pixmap path
   */
  /* if (cache)*/ {
    if (!PIXMAPFILEPATHCACHE) {
      XrmName xrm_name[2];
      XrmClass xrm_class[2];
      XrmRepresentation rep_type;
      XrmValue value;

      xrm_name[0] = XrmStringToName ("pixmapFilePath");
      xrm_name[1] = 0;
      xrm_class[0] = XrmStringToClass ("PixmapFilePath");
      xrm_class[1] = 0;
      if (!XrmGetDatabase(dpy)) {
	(void) XGetDefault (dpy, "", "");
      }
      if (XrmQGetResource (XrmGetDatabase(dpy), xrm_name, xrm_class,
			   &rep_type, &value) &&
	  rep_type == XrmStringToQuark(XtRString)) {
	PIXMAPFILEPATHCACHE =
	  split_path_string (value.addr);
      }
    }
    file_paths = PIXMAPFILEPATHCACHE;
  }


  /*
   * Search order:
   *    1.  name if it begins with / or ./
   *    2.  "each prefix in file_paths"/name
   *    3.  PIXMAPDIR/name
   *    4.  name if didn't begin with / or .
   */

#ifndef PIXMAPDIR
#define PIXMAPDIR "/usr/share/pixmaps"
#endif

  for (i = 1; i <= 4; i++) {
    XpmAttributes	xpmattr;
    char *fn = filename;

    switch (i) {
    case 1:
      /* es wird nach
         "/path"
         "./path"
         "../path"
         gesucht
      */

      if(!(
         (name[0]=='/') /* case 1 */
         ||
         (name[0]=='.' && name[1]=='/' ) /* case 2 */
         ||
         (name[0]=='.' && name[1]=='.' && name[2]=='/' ) /* case 3 */
             )) continue;
      fn = name;
      try_plain_name = False;
      break;
    case 2:
      if (file_paths && *file_paths) {
	snprintf (filename, sizeof(filename), "%s/%s", *file_paths, name);
	file_paths++;		/* next path */
	i--;			/* retry case 2 */
	break;
      }
      continue;
    case 3:
      snprintf (filename, sizeof(filename), "%s/%s", PIXMAPDIR, name);
      break;
    case 4:
      if (!try_plain_name) continue;
      fn = name;
      break;
    }

    xpmattr.visual = visual;
    xpmattr.colormap = colormap;
    xpmattr.valuemask = XpmVisual|XpmColormap| (pixels?XpmReturnPixels:0);
    status = XpmReadFileToPixmap(dpy, root, fn, rval, mask, &xpmattr);
    if (status == XpmSuccess) {
      if (name_ret) *name_ret = XtNewString(fn);
      if (widthp) *widthp = xpmattr.width;
      if (heightp) *heightp = xpmattr.height;
      if (pixels) *pixels = xpmattr.pixels;
      if (npixels) *npixels = xpmattr.npixels;
      return 1;
    } else if (status != XpmOpenFailed) {
      break;
    }
  }
  return 0;
}
#endif

#ifndef NO_XPM

typedef struct XfwfCvtStrToPmap_recyclerec {
  Pixmap	pmap;
  Pixel		*pixels;
  unsigned	npixels;
  struct XfwfCvtStrToPmap_recyclerec	*next;
} recyclerec;

static recyclerec *head=0;

#endif

XtConvertArgRec  Xfwf_StringToPixmap_Args[] = {
  { XtWidgetBaseOffset, (XtPointer) XtOffset(Widget, core.screen),
      sizeof(Screen*) },
  { XtWidgetBaseOffset, (XtPointer) XtOffset(Widget, core.colormap),
      sizeof(Colormap) },
  { XtWidgetBaseOffset, (XtPointer) XtOffset(Widget, core.self),
      sizeof(Widget) },
};

int Xfwf_Num_StringToPixmap_Args = XtNumber(Xfwf_StringToPixmap_Args);

int Xfwf_StringToPixmap_AssumeDefaultVisual = 1;

/* write linked list to store Pixel arrays for freeing with destructor */

Boolean XfwfCvtStringToPixmap(dpy, args, num_args, fromVal, toVal,
			      converter_data)
   Display   *dpy;
   XrmValue  *args;
   Cardinal  *num_args;
   XrmValue  *fromVal;
   XrmValue  *toVal;
   XtPointer *converter_data;
{
  Screen	*screen;
  Colormap	colormap;
  Widget	temp;
  Visual	*visual;
  Arg	arg;
  char	*name;

   if (*num_args != Xfwf_Num_StringToPixmap_Args)
       XtAppErrorMsg(XtDisplayToApplicationContext(dpy),
          "cvtStringToPixmap", "wrongParameters", "XfwfToolkitError",
          "String to Pixmap conversion needs screen, colormap, and widget_self arguments",
          (String *)NULL, (Cardinal *)NULL);

  screen = *((Screen* *)args[0].addr);

  colormap = *((Colormap *)args[1].addr);

  if (Xfwf_StringToPixmap_AssumeDefaultVisual) {
    visual = screen->root_visual;
  } else {
    visual = CopyFromParent;
    temp = *((Widget *)args[2].addr);
    XtSetArg(arg, XtNvisual, &visual);
    while (temp && visual == CopyFromParent) {
      XtGetValues(temp, &arg, 1);
      temp = XtParent(temp);
    }
    if (!temp)
      visual = screen->root_visual;
  }

  name = (char*) fromVal->addr;

  if (0==XmuCompareISOLatin1(name, "None")) {
    done_bob(Pixmap, None);
    return 1;
  } else if (0==XmuCompareISOLatin1(name, "ParentRelative")) {
    done_bob(Pixmap, ParentRelative);
    return 1;
  } else if (0==XmuCompareISOLatin1(name, "CopyFromParent")) {
    done_bob(Pixmap, CopyFromParent);
    return 1;
  } else if (0==XmuCompareISOLatin1(name, "XtUnspecifiedPixmap")) {
    done_bob(Pixmap, XtUnspecifiedPixmap);
    return 1;
  } else {
#ifndef NO_XPM
    Pixmap	pmap;
    Pixel	*pixels;
    unsigned	npixels;
    recyclerec	*temp;
    if ( ! XfwfLocatePixmapFile(screen, colormap, visual,
				name, &pmap, (Pixmap*)0,
				(char**)0, (int*)0, (int*)0,
				&pixels, &npixels)) {
#endif
      XtStringConversionWarning(name, XtRPixmap);
      return 0;
#ifndef NO_XPM
    }

    temp = (recyclerec*)malloc(sizeof(*temp));
    temp->next = head;
    temp->pmap = pmap;
    temp->pixels = pixels;
    temp->npixels = npixels;
    head = temp;

    done_bob(Pixmap, pmap);
    return 1;
#endif
  }
}

void XfwfStringToPixmapDestructor(app, to, converter_data, args, num_args)
      XtAppContext app;
      XrmValue *to;
      XtPointer converter_data;
      XrmValue *args;
      Cardinal *num_args;
{
#ifndef NO_XPM
  Screen	*screen = *((Screen* *)args[0].addr);
  Colormap	colormap = *((Colormap *)args[1].addr);
  Display	*dpy = DisplayOfScreen(screen);
  Pixmap	pmap = *(Pixmap*)to->addr;
  recyclerec	**scan;

  for (scan = &head; *scan; scan = &(*scan)->next) {
    if ((*scan)->pmap == pmap)
      break;
  }

  if (!*scan) {
#if 1
    /* ah, it was one of the special cases */
#else
    XtAppWarningMsg
      (app, "Improper Free", "cvtStringToPixmap", "XfwfLibraryError",
       "String to Pixmap destructor called to free a pixmap that wasn't allocated",
       (String*)0, (Cardinal*)0 );
#endif
    return;
  }

  XFreePixmap(dpy, pmap);
  XFreeColors(dpy, colormap, (*scan)->pixels, (*scan)->npixels, 0L);
  free((*scan)->pixels);

  {
    recyclerec	*temp = *scan;
    *scan = temp->next;
    free(temp);
  }

#endif

}

void XfwfInstallStringToPixmapConverter()
{
  XtSetTypeConverter
    (XtRString, XtRPixmap, XfwfCvtStringToPixmap,
     Xfwf_StringToPixmap_Args, Xfwf_Num_StringToPixmap_Args,
     XtCacheByDisplay|XtCacheRefCount, XfwfStringToPixmapDestructor);
}

/* ---- Pen.c ---- */

#include "Pen.h"
#include "StrToPmap.h"

#include <X11/Xmu/Drawing.h>
#include <X11/Xmu/CharSet.h>

#include <X11/IntrinsicP.h>
#include <X11/StringDefs.h>
#include <X11/CoreP.h>
#include <X11/Shell.h>
#include <stdlib.h>

/* I have observed that resource converters can be called before the
   widgets initialize methods have been called.

   One of the results of this is that the window field of the core
   part is garbage.  We must therefore save the window field in a temp
   variable (in case it's NOT garbage), set it to zero, call XtGetGC
   (which will do some magic), and then restore the window field.

   It bites.

   */

int SameXfwfPen(a,b)
     XfwfPen	*a,*b;
{
  return 0 == memcmp((char*)a,(char*)b,sizeof(*a));
}

int ValidateXfwfPen(w, pen)
     Widget	w;
     XfwfPen	*pen;
{
  Drawable	win = w->core.window;

  if (pen->gc!=0)
    return 1;

  w->core.window = 0;		/* see note above */
  pen->gc = XtGetGC(w, pen->mask, &pen->xgcv);
  w->core.window = win;

  pen->user_gc = 0;

  return pen->gc != 0;
}

int FreeXfwfPen(w, pen)
     Widget	w;
     XfwfPen	*pen;
{
  Screen	*screen;
  Display	*dpy;
  if (!pen->user_gc) {
    XtReleaseGC(w, pen->gc);
    pen->gc = 0;
  }
  if (!XtIsWidget(w))
    w = XtParent(w);
  screen = XtScreen(w);
  dpy = XtDisplay(w);
  if (!pen->user_xgcv) {
    if (pen->mask&GCForeground &&
	/* these checks are a bad hack */
	pen->xgcv.foreground != WhitePixelOfScreen(screen) &&
	pen->xgcv.foreground != BlackPixelOfScreen(screen))
      XFreeColors(dpy, w->core.colormap,
		  &pen->xgcv.foreground, 1, 0L);
    if (pen->mask&GCBackground &&
	/* these checks are a bad hack */
	pen->xgcv.background != WhitePixelOfScreen(screen) &&
	pen->xgcv.background != BlackPixelOfScreen(screen))
      XFreeColors(dpy, w->core.colormap,
		  &pen->xgcv.background, 1, 0L);
    if (pen->mask&GCTile)
      XFreePixmap(dpy, pen->xgcv.tile);
    if (pen->mask&GCStipple)
      XFreePixmap(dpy, pen->xgcv.stipple);
    pen->mask &= ~XfwfPenGCBits;
  }
  if (pen->colors) {
    XFreeColors(dpy, w->core.colormap, pen->colors, pen->ncolors, 0L);
    free((char*)pen->colors);
    pen->colors = 0;
  }

  return 1;			/* no failure */
}

static int convert_pixel(dpy, screen, cmap, name, pixel)
     Display	*dpy;
     Screen	*screen;
     Colormap	cmap;
     char	*name;
     unsigned long	*pixel;
{
  if (0 == XmuCompareISOLatin1(name, XtDefaultBackground)) {
    *pixel = BlackPixelOfScreen(screen);
  } else if (0 == XmuCompareISOLatin1(name, XtDefaultForeground)) {
    *pixel = WhitePixelOfScreen(screen);
  } else {
    XColor	rval, blah;
    if (!XAllocNamedColor(dpy, cmap, name, &rval, &blah)) {
      return 0;
    }
    *pixel = rval.pixel;
  }
  return 1;
}


XtConvertArgRec  Xfwf_StringToPen_Args[] = {
  { XtWidgetBaseOffset, (XtPointer) XtOffset(Widget, core.screen),
      sizeof(Screen*) },
  { XtWidgetBaseOffset, (XtPointer) XtOffset(Widget, core.colormap),
      sizeof(Colormap) },
  { XtBaseOffset, (XtPointer) XtOffset(Object, object.self),
      sizeof(Object) },
};

int Xfwf_Num_StringToPen_Args = XtNumber(Xfwf_StringToPen_Args);

Boolean ConvertStringToPen(dpy, screen, colormap, w, src, dest)
     Display	*dpy;
     Screen	*screen;
     Colormap	colormap;
     Widget	w;		/* could be an Object */
     char	*src;
     XfwfPen	*dest;
{
  char		*scan, *s;

  /* zero all values */
  dest->gc = 0;
  dest->mask = 0;
  dest->colors = 0;
  dest->user_xgcv = 0;
  dest->user_gc = 0;

  src = XtNewString(src);

  scan = src;
  while (1) {
    s = scan;
    for (; *scan && *scan != ':'; scan++)
      ;
    if (scan==s) {
      if (scan!=src) {
	Drawable	win = w->core.window;

	w->core.window = 0;
	dest->gc = XtGetGC(w, dest->mask, &dest->xgcv);
	w->core.window = win;
      }
      break;
    }
    *scan = 0;
    scan++;

    /* s points to the first token, a code word */

    /* Draw using a solid color */
    if (0==XmuCompareISOLatin1(s, "solid")) {
      /* solid:pixel */
      dest->xgcv.fill_style = FillSolid;
      dest->mask |= GCFillStyle;
      if (!convert_pixel(dpy, screen, colormap, scan, &dest->xgcv.foreground))
	break;
      dest->mask |= GCForeground;
      scan += strlen(scan);

      /* draw using a foreground and a stipple pattern */
    } else if (0==XmuCompareISOLatin1(s, "stipple")) {
      /* stipple:pixel,bitmap */
      int	dummy;
      s = scan;
      for(; *scan && *scan != ','; scan++)
	;
      *scan = 0;
      scan++;

      dest->xgcv.fill_style = FillStippled;
      dest->mask |= GCFillStyle;

      if (!convert_pixel(dpy, screen, colormap, s, &dest->xgcv.foreground))
	break;
      dest->mask |= GCForeground;

      dest->xgcv.stipple = XmuLocateBitmapFile(screen, scan, (char*)0, 0,
					  &dummy, &dummy, &dummy, &dummy);
      if (dest->xgcv.stipple == None)
	break;
      dest->mask |= GCStipple;

      scan += strlen(scan);

      /* draw using a foreground and background and an opaque stipple pattern*/
    } else if (0==XmuCompareISOLatin1(s, "opaque-stipple")) {
      /* opaque-stipple:pixel,pixel,bitmap */
      int	dummy;
      s = scan;
      for(; *scan && *scan != ','; scan++)
	;
      *scan = 0;
      scan++;

      dest->xgcv.fill_style = FillOpaqueStippled;
      dest->mask |= GCFillStyle;

      if (!convert_pixel(dpy, screen, colormap, s, &dest->xgcv.foreground))
	break;
      dest->mask |= GCForeground;

      s = scan;
      for(; *scan && *scan != ','; scan++)
	;
      *scan = 0;
      scan++;

      if (!convert_pixel(dpy, screen, colormap, s, &dest->xgcv.background))
	break;
      dest->mask |= GCBackground;

      if (0==XmuCompareISOLatin1(scan, "XtCheckerBitmap")) {
	static char pixmap_bits[] = {
	  0x02, 0x01,
	};
	dest->xgcv.stipple = XCreateBitmapFromData
	  (dpy, RootWindowOfScreen(screen), pixmap_bits, 2, 2);
      } else {
	dest->xgcv.stipple = XmuLocateBitmapFile(screen, scan, (char*)0, 0,
						 &dummy, &dummy, &dummy,
						 &dummy);
      }

      if (dest->xgcv.stipple == None)
	break;
      dest->mask |= GCStipple;

      scan += strlen(scan);

#if 0
      /* Draw using a pixmap tile */
    } else if (0==XmuCompareISOLatin1(s, "tile")) {
      /* tile:pixmap */
      Visual	*visual;

      if (Xfwf_StringToPixmap_AssumeDefaultVisual) {
	visual = screen->root_visual;
      } else {
	Arg	arg;
	Widget	temp = w;
	visual = CopyFromParent;
	XtSetArg(arg, XtNvisual, &visual);
	while (temp && visual == CopyFromParent) {
	  XtGetValues(temp, &arg, 1);
	  temp = XtParent(temp);
	}
	if (!temp)
	  visual = screen->root_visual;
      }

      dest->xgcv.fill_style = FillTiled;
      dest->mask |= GCFillStyle;

#if 0
      {
	XrmValue	to, from;
	from.addr = scan;
	from.size = ?
	to.addr = &dest->xgcv.tile;
	to.size = sizeof(dest->xgcv.tile);
	XtConvertAndStore(w, XtRString, &from, XtRPixmap, &to);
      }
#else
      if (!XfwfLocatePixmapFile(screen, colormap, visual, scan,
				, (Pixmap*)0, (char**)0,
				(int*)0, (int*)0,
				&dest->colors, &dest->ncolors))
	break;
#endif
      dest->mask |= GCTile;

      scan += strlen(scan);
#endif
      /* if the depth is one, use one pen style, otherwise use the other */
    } else if (0==XmuCompareISOLatin1(s, "mono")) {
      /* mono:spec|spec */
      int	depth;

      s = scan;
      for(; *scan && *scan != '|'; scan++)
	;
      *scan = 0;
      scan++;

      depth = ((XtIsWidget(w)) ? w : XtParent(w) )
	->core.depth;

      if (depth<2) {
      /* if it's mono, parse the first spec */
	scan = s;
      } /* else, parse the second spec */
    } else {
      break;
    }
  }

  XtFree(src);

  if (dest->gc) {
    return 1;
  } else {
    /* clean up resources we might have allocated */
    FreeXfwfPen(w, dest);
    return 0;
  }
}


Boolean XfwfCvtStringToPen(dpy, args, num_args, fromVal, toVal,
			   converter_data)
     Display   *dpy;
     XrmValue  *args;
     Cardinal  *num_args;
     XrmValue  *fromVal;
     XrmValue  *toVal;
     XtPointer *converter_data;
{
  Screen	*screen;
  Colormap	colormap;
  Object	o;
  Widget	w;
  XfwfPen	*dest;
/*  char		*src;*/

  screen = *((Screen* *)args[0].addr);

  colormap = *((Colormap *)args[1].addr);

  o = *((Object *)args[2].addr);
  w = (Widget) o;

  {
    if (toVal->addr != NULL) {
      if (toVal->size < sizeof(XfwfPen*)) {
	toVal->size = sizeof(XfwfPen*);
	return False;
      }
    }
    else {
      static XfwfPen* static_val;
      toVal->addr = (XPointer)&static_val;
    }
    toVal->size = sizeof(XfwfPen*);
  }
  dest = *(XfwfPen**)toVal->addr = (XfwfPen*)XtMalloc(sizeof(XfwfPen));

  if (ConvertStringToPen(dpy, screen, colormap, w,
			 (char*)fromVal->addr, dest)) {
    return 1;
  } else {
    XtFree((XtPointer)dest);
    /* issue a warning */
    XtStringConversionWarning((char*)fromVal->addr, XtRXfwfPenPtr);
    return 0;
  }
}

void XfwfStringToPenDestructor(app, to, converter_data, args, num_args)
      XtAppContext app;
      XrmValue *to;
      XtPointer converter_data;
      XrmValue *args;
      Cardinal *num_args;
{
  XfwfPen	*pen = *(XfwfPen**)to->addr;
  FreeXfwfPen((Widget)*(Object*)args[2].addr, pen);
  XtFree((char*)pen);
}

void XfwfInstallStringToPenConverter()
{
  XtSetTypeConverter
    (XtRString, XtRXfwfPenPtr, XfwfCvtStringToPen,
     Xfwf_StringToPen_Args, Xfwf_Num_StringToPen_Args,
     XtCacheByDisplay|XtCacheRefCount, XfwfStringToPenDestructor);
}

/* ---- Alignment converter (formerly Common.widget) ---- */

static Boolean cvtStringToAlignment(Display *display, XrmValuePtr args,
    Cardinal *num_args, XrmValuePtr from, XrmValuePtr to,
    XtPointer *converter_data)
{
    Alignment a = 0;
    const char *s = (const char*) from->addr;
    char word[16];

    if (*num_args != 0)
        XtAppErrorMsg(XtDisplayToApplicationContext(display),
                      "cvtStringToAlignment", "wrongParameters",
                      "XtToolkitError",
                      "String to Alignment conversion needs no arguments",
                      (String*) NULL, (Cardinal*) NULL);

    while (*s) {
        unsigned int n = 0;
        for (; isspace((unsigned char)*s); s++) ;
        if (!*s) break;
        while (*s && ! isspace((unsigned char)*s)) {
            if (n < sizeof(word) - 1) word[n++] = *s;
            s++;
        }
        word[n] = '\0';
        if (XmuCompareISOLatin1(word, "top") == 0) a |= XfwfTop;
        else if (XmuCompareISOLatin1(word, "bottom") == 0) a |= XfwfBottom;
        else if (XmuCompareISOLatin1(word, "center") == 0) ; /* skip */
        else if (XmuCompareISOLatin1(word, "left") == 0) a |= XfwfLeft;
        else if (XmuCompareISOLatin1(word, "right") == 0) a |= XfwfRight;
        else if (XmuCompareISOLatin1(word, "justify") == 0) a |= XfwfJustify;
        else {
            XtDisplayStringConversionWarning(display, (char*) from->addr,
                                             "Alignment");
            break;
        }
    }
    done_bert(Alignment, a);
}

static Boolean cvtAlignmentToString(Display *display, XrmValuePtr args,
    Cardinal *num_args, XrmValuePtr from, XrmValuePtr to,
    XtPointer *converter_data)
{
    Alignment *a = (Alignment*) from->addr;

    if (*num_args != 0)
        XtAppErrorMsg(XtDisplayToApplicationContext(display),
                      "cvtAlignmentToString", "wrongParameters",
                      "XtToolkitError",
                      "Alignment to String conversion needs no arguments",
                      (String*) NULL, (Cardinal*) NULL);
    switch (*a) {
    case XfwfCenter: done_bert(String, "center");
    case XfwfBottom: done_bert(String, "bottom");
    case XfwfTop: done_bert(String, "top");
    case XfwfLeft: done_bert(String, "left");
    case XfwfRight: done_bert(String, "right");
    case XfwfJustify: done_bert(String, "justify");
    case XfwfBottom + XfwfLeft: done_bert(String, "bottom left");
    case XfwfBottom + XfwfRight: done_bert(String, "bottom right");
    case XfwfTop + XfwfLeft: done_bert(String, "top left");
    case XfwfTop + XfwfRight: done_bert(String, "top right");
    default: done_bert(String, "unknown");
    }
    return True;
}

/* ---- FrameType/ShadowScheme converters (formerly Frame.widget) ---- */

Boolean cvtStringToFrameType(Display *display, XrmValuePtr args,
    Cardinal *num_args, XrmValuePtr from, XrmValuePtr to,
    XtPointer *converter_data)
{
    String s = (String) from->addr;

    if (*num_args != 0)
        XtAppErrorMsg(XtDisplayToApplicationContext(display),
                      "cvtStringToFrameType", "wrongParameters",
                      "XtToolkitError",
                      "String to frame type conversion needs no arguments",
                      (String*) NULL, (Cardinal*) NULL);

    if (XmuCompareISOLatin1(s, "raised") == 0) done_bert(FrameType, XfwfRaised);
    if (XmuCompareISOLatin1(s, "sunken") == 0) done_bert(FrameType, XfwfSunken);
    if (XmuCompareISOLatin1(s, "chiseled") == 0) done_bert(FrameType, XfwfChiseled);
    if (XmuCompareISOLatin1(s, "ledged") == 0) done_bert(FrameType, XfwfLedged);
    XtDisplayStringConversionWarning(display, s, XtRFrameType);
    done_bert(FrameType, XfwfRaised);
}

Boolean cvtFrameTypeToString(Display *display, XrmValuePtr args,
    Cardinal *num_args, XrmValuePtr from, XrmValuePtr to,
    XtPointer *converter_data)
{
    if (*num_args != 0)
        XtAppErrorMsg(XtDisplayToApplicationContext(display),
                      "cvtFrameTypeToString", "wrongParameters",
                      "XtToolkitError",
                      "Frame type to String conversion needs no arguments",
                      (String*) NULL, (Cardinal*) NULL);
    switch (*(FrameType*)from->addr) {
    case XfwfRaised: done_bert(String, "raised");
    case XfwfSunken: done_bert(String, "sunken");
    case XfwfChiseled: done_bert(String, "chiseled");
    case XfwfLedged: done_bert(String, "ledged");
    default: XtError("Illegal FrameType");
    }
    return True;
}

Boolean cvtStringToShadowScheme(Display *display, XrmValuePtr args,
    Cardinal *num_args, XrmValuePtr from, XrmValuePtr to,
    XtPointer *converter_data)
{
    String s = (String) from->addr;

    if (*num_args != 0)
        XtAppErrorMsg(XtDisplayToApplicationContext(display),
                      "cvtStringToShadowScheme", "wrongParameters",
                      "XtToolkitError",
                      "String to shadow scheme conversion needs no arguments",
                      (String*) NULL, (Cardinal*) NULL);

    if (XmuCompareISOLatin1(s, "auto")==0) done_bert(ShadowScheme, XfwfAuto);
    if (XmuCompareISOLatin1(s, "color")==0) done_bert(ShadowScheme, XfwfColor);
    if (XmuCompareISOLatin1(s, "stipple")==0) done_bert(ShadowScheme, XfwfStipple);
    XtDisplayStringConversionWarning(display, s, XtRShadowScheme);
    done_bert(ShadowScheme, XfwfAuto);
}

Boolean cvtShadowSchemeToString(Display *display, XrmValuePtr args,
    Cardinal *num_args, XrmValuePtr from, XrmValuePtr to,
    XtPointer *converter_data)
{
    if (*num_args != 0)
        XtAppErrorMsg(XtDisplayToApplicationContext(display),
                      "cvtShadowSchemeToString", "wrongParameters",
                      "XtToolkitError",
                      "Shadow scheme to String conversion needs no arguments",
                      (String*) NULL, (Cardinal*) NULL);

    switch (*(ShadowScheme*)from->addr) {
    case XfwfAuto: done_bert(String, "auto");
    case XfwfColor: done_bert(String, "color");
    case XfwfStipple: done_bert(String, "stipple");
    default: XtError("Illegal ShadowScheme");
    }
    return True;
}

/* ---- FillType converter (formerly gridbox_core.c) ---- */

static Boolean cvtStringToFillType(Display *dpy, XrmValuePtr args,
    Cardinal *num_args, XrmValuePtr fromVal, XrmValuePtr toVal,
    XtPointer *data)
{
    String str = (String)fromVal->addr;
    FillType fillType;

    if (XmuCompareISOLatin1(str, "none") == 0  ||
        XmuCompareISOLatin1(str, "fillnone") == 0)
        fillType = FillNone;
    else if (XmuCompareISOLatin1(str, "width") == 0  ||
             XmuCompareISOLatin1(str, "fillwidth") == 0  ||
             XmuCompareISOLatin1(str, "horizontal") == 0  ||
             XmuCompareISOLatin1(str, "x") == 0)
        fillType = FillWidth;
    else if (XmuCompareISOLatin1(str, "height") == 0  ||
             XmuCompareISOLatin1(str, "fillheight") == 0  ||
             XmuCompareISOLatin1(str, "vertical") == 0  ||
             XmuCompareISOLatin1(str, "y") == 0)
        fillType = FillHeight;
    else if (XmuCompareISOLatin1(str, "both") == 0  ||
             XmuCompareISOLatin1(str, "fillboth") == 0  ||
             XmuCompareISOLatin1(str, "all") == 0  ||
             XmuCompareISOLatin1(str, "xy") == 0)
        fillType = FillBoth;
    else {
        XtStringConversionWarning(fromVal->addr, XtRFillType);
        return False;
    }

    done_bob(FillType, fillType);
    return True;
}

/* ---- converter arguments and central registration ---- */

static XtConvertArgRec icon_args[] = {
    { XtWidgetBaseOffset, 0, sizeof(Widget) },
    { XtWidgetBaseOffset, (XtPointer) XtOffsetOf(CommonRec, core.colormap),
      sizeof(Colormap) },
    { XtWidgetBaseOffset, (XtPointer) XtOffsetOf(CommonRec, common.xcc),
      sizeof(XCC) }
};

static XtConvertArgRec color_args[] = {
    { XtWidgetBaseOffset, (XtPointer) XtOffsetOf(CommonRec, core.colormap),
      sizeof(Colormap) },
    { XtWidgetBaseOffset, (XtPointer) XtOffsetOf(CommonRec, common.xcc),
      sizeof(XCC) }
};

static XtConvertArgRec bitmap_screen_arg[] = {
    { XtBaseOffset, (XtPointer) XtOffset(Widget, core.screen),
      sizeof(Screen*) }
};

void converters_init(void)
{
    static Boolean first_time = True;
    if (first_time == False)
        return;
    first_time = False;

    XtSetTypeConverter(XtRString, XtRDistance, _CvtStringToDistance,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRString, XtRQVar, _CvtStringToQVar,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRDistance, XtRString, _CvtDistanceToString,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRString, XtRArrayChar, _CvtStringToArrayChar,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRArrayChar, XtRString, _CvtArrayCharToString,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRString, XtRArrayInt, _CvtStringToArrayInt,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRArrayInt, XtRString, _CvtArrayIntToString,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRInt, XtRAnesthetic, _CvtIntToAnesthetic,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRString, XtRStringArray, cvtStringToStringArray,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRString, "StringMArray", _CvtStringToStringMArray,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter("StringMArray", XtRString, _CvtStringMArrayToString,
                       NULL, 0, XtCacheNone, NULL);

    XtSetTypeConverter(XtRString, "Alignment", cvtStringToAlignment,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter("Alignment", XtRString, cvtAlignmentToString,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRString, XtRFrameType, cvtStringToFrameType,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRFrameType, XtRString, cvtFrameTypeToString,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRString, XtRShadowScheme, cvtStringToShadowScheme,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRShadowScheme, XtRString, cvtShadowSchemeToString,
                       NULL, 0, XtCacheNone, NULL);
    XtAddConverter(XtRString, XtRBitmap, XmuCvtStringToBitmap,
                   bitmap_screen_arg, XtNumber(bitmap_screen_arg));
    XtAddConverter(XtRString, XtRGravity, XmuCvtStringToGravity, NULL, 0);
    XtSetTypeConverter(XtRString, XtRFillType, cvtStringToFillType,
                       NULL, 0, XtCacheNone, NULL);
#ifndef NO_XPM
    XtSetTypeConverter(XtRString, "Icon", cvtStringToIcon,
                       icon_args, XtNumber(icon_args),
                       XtCacheByDisplay, cvtIconDestructor);
#endif
    XtSetTypeConverter(XtRString, "StringArray", cvtStringToStringArray,
                       NULL, 0, XtCacheNone, NULL);
    XtSetTypeConverter(XtRString, XtRColor, cvtStringToColor,
                       color_args, XtNumber(color_args),
                       XtCacheNone, NULL);

    register_xft_converters();
}

void converters_xft_init(void)
{
    converters_init();
}
