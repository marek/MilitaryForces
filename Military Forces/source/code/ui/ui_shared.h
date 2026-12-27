/*
 * $Id: ui_shared.h,v 1.7 2005-11-21 17:28:32 thebjoern Exp $
*/
#ifndef __UI_SHARED_H__
#define __UI_SHARED_H__


#include "../game/q_shared.h"
#include "../cgame/tr_types.h"
#include "keycodes.h"

#include "menudef.h"

// custom chat system
enum CustomChatMode {
	CCHAT_ALL,
	CCHAT_TEAM,
	CCHAT_TARGET,
	CCHAT_ATTACK,
	MAX_CCHAT
};

inline constexpr int MAX_CHAT_LEN = 256;
inline constexpr float CHAT_TEXT_SCALE = 0.25f;

struct chat_t {
	bool active;			// active?
	CustomChatMode mode;		// e.g. global chat, team chat, ...
	char text[ MAX_CHAT_LEN ];	// TODO: possibly make this dynamic to save memory
	int cindex;					// character index we are currently on
	float cursorAlpha;			// gfx
	bool cursorDir;			// gfx
	bool lockEntry;			// set to true to prevent more characters being typed
};

// cursor gfx
enum CursorEnum 
{
	CURSOR_NORMAL,
	CURSOR_WAIT,
	MAX_CURSORS
};

enum textJustify_t {
	LEFT_JUSTIFY,
	CENTRE_JUSTIFY,
	RIGHT_JUSTIFY
};

// simple timing macros
//#define CG_FRAME_SECOND_FRACTION (cg.frametime/1000.0f)
//#define UI_FRAME_SECOND_FRACTION (uiInfo.dcUI.frameTime_/1000.0f)



inline constexpr int MAX_MENUNAME = 32;
inline constexpr int MAX_ITEMTEXT = 64;
inline constexpr int MAX_ITEMACTION = 64;
inline constexpr int MAX_MENUDEFFILE = 4096;
inline constexpr int MAX_MENUFILE = 32768;
inline constexpr int MAX_MENUS = 64;
inline constexpr int MAX_MENUITEMS = 256;
inline constexpr int MAX_COLOR_RANGES = 10;
inline constexpr int MAX_OPEN_MENUS = 16;

inline constexpr int WINDOW_MOUSEOVER = 0x00000001; // mouse is over it, non exclusive
inline constexpr int WINDOW_HASFOCUS = 0x00000002; // has cursor focus, exclusive
inline constexpr int WINDOW_VISIBLE = 0x00000004; // is visible
inline constexpr int WINDOW_GREY = 0x00000008; // is visible but grey ( non-active )
inline constexpr int WINDOW_DECORATION = 0x00000010; // for decoration only, no mouse, keyboard, etc..
inline constexpr int WINDOW_FADINGOUT = 0x00000020; // fading out, non-active
inline constexpr int WINDOW_FADINGIN = 0x00000040; // fading in
inline constexpr int WINDOW_MOUSEOVERTEXT = 0x00000080; // mouse is over it, non exclusive
inline constexpr int WINDOW_INTRANSITION = 0x00000100; // window is in transition
inline constexpr int WINDOW_FORECOLORSET = 0x00000200; // forecolor was explicitly set ( used to color alpha images or not )
inline constexpr int WINDOW_HORIZONTAL = 0x00000400; // for list boxes and sliders, vertical is default this is set of horizontal
inline constexpr int WINDOW_LB_LEFTARROW = 0x00000800; // mouse is over left/up arrow
inline constexpr int WINDOW_LB_RIGHTARROW = 0x00001000; // mouse is over right/down arrow
inline constexpr int WINDOW_LB_THUMB = 0x00002000; // mouse is over thumb
inline constexpr int WINDOW_LB_PGUP = 0x00004000; // mouse is over page up
inline constexpr int WINDOW_LB_PGDN = 0x00008000; // mouse is over page down
inline constexpr int WINDOW_ORBITING = 0x00010000; // item is in orbit
inline constexpr int WINDOW_OOB_CLICK = 0x00020000; // close on out of bounds click
inline constexpr int WINDOW_WRAPPED = 0x00040000; // manually wrap text
inline constexpr int WINDOW_AUTOWRAPPED = 0x00080000; // auto wrap text
inline constexpr int WINDOW_FORCED = 0x00100000; // forced open
inline constexpr int WINDOW_POPUP = 0x00200000; // popup
inline constexpr int WINDOW_BACKCOLORSET = 0x00400000; // backcolor was explicitly set
inline constexpr int WINDOW_TIMEDVISIBLE = 0x00800000; // visibility timing ( NOT implemented )
inline constexpr int WINDOW_FILL = 0x01000000; // full screen
inline constexpr int WINDOW_BOLD = 0x04000000; // text uses the bold font
inline constexpr int WINDOW_FILL_HEIGHT = 0x02000000; // full screen height

// where a menu is placed when the display has another shape than the menu's design size
inline constexpr int ANCHOR_START = 0;	// left or top
inline constexpr int ANCHOR_CENTER = 1;
inline constexpr int ANCHOR_END = 2;		// right or bottom

inline constexpr int LAYOUT_NONE = 0;
inline constexpr int LAYOUT_COLUMN = 1;		// items one below the other
inline constexpr int LAYOUT_ROW = 2;			// items side by side

inline constexpr int CONTROL_STEPPER = 0;	// shows the current choice between two arrows
inline constexpr int CONTROL_SEGMENTED = 1;	// shows all choices side by side
inline constexpr int CONTROL_DROPDOWN = 2;	// shows the current choice, a list opens below it

inline constexpr int CONTROL_COUNTER = 3;	// a number between two arrows

inline constexpr int FULLSCREEN_NEVER = 0;
inline constexpr int FULLSCREEN_ALWAYS = 1;
inline constexpr int FULLSCREEN_OUT_OF_GAME = 2;	// covers the display, except during a match, where the game shows behind it

inline constexpr int HOVER_BACK = 1;
inline constexpr int HOVER_FORE = 2;
inline constexpr int HOVER_BORDER = 4;
inline constexpr float HOVER_MSEC = 120;	// msec to fade to the hover colours and back


// CGAME cursor type bits
inline constexpr int CURSOR_NONE = 0x00000001;
inline constexpr int CURSOR_ARROW = 0x00000002;
inline constexpr int CURSOR_SIZER = 0x00000004;

#ifdef CGAME
#define STRING_POOL_SIZE 128*1024
#else
#define STRING_POOL_SIZE 384*1024
#endif
inline constexpr int MAX_STRING_HANDLES = 4096;

inline constexpr int MAX_SCRIPT_ARGS = 12;
inline constexpr int MAX_EDITFIELD = 256;

#define ASSET_GRADIENTBAR			"ui/assets/gradientbar2.tga"
#define	ASSET_VERTICALGRADIENT		"ui/assets/verticalgradient.tga"
#define ASSET_SCROLLBAR             "ui/assets/scrollbar.tga"
#define ASSET_SCROLLBAR_ARROWDOWN   "ui/assets/scrollbar_arrow_dwn_a.tga"
#define ASSET_SCROLLBAR_ARROWUP     "ui/assets/scrollbar_arrow_up_a.tga"
#define ASSET_SCROLLBAR_ARROWLEFT   "ui/assets/scrollbar_arrow_left.tga"
#define ASSET_SCROLLBAR_ARROWRIGHT  "ui/assets/scrollbar_arrow_right.tga"
#define ASSET_SCROLL_THUMB          "ui/assets/scrollbar_thumb.tga"
#define ASSET_SLIDER_BAR			"ui/assets/slider.tga"
#define ASSET_SLIDER_THUMB			"ui/assets/sliderbutton.tga"
inline constexpr double SCROLLBAR_SIZE = 16.0;
inline constexpr double SLIDER_WIDTH = 96.0;
inline constexpr double SLIDER_HEIGHT = 16.0;
inline constexpr double SLIDER_THUMB_WIDTH = 12.0;
inline constexpr double SLIDER_THUMB_HEIGHT = 20.0;
inline constexpr int NUM_CROSSHAIRS = 1;

struct scriptDef_t {
  const char *command;
  const char *args[MAX_SCRIPT_ARGS];
};


struct rectDef_t
{
	float x;    // horiz position
	float y;    // vert position
	float w;    // width
	float h;    // height;
} ;

typedef rectDef_t Rectangle;

// FIXME: do something to separate text vs window stuff
struct windowDef_t {
  Rectangle rect;                 // client coord rectangle
  Rectangle rectClient;           // screen coord rectangle
  const char *name;               //
  const char *group;              // if it belongs to a group
  const char *cinematicName;		  // cinematic name
  int cinematic;								  // cinematic handle
  int style;                      //
  int border;                     //
  int ownerDraw;									// ownerDraw style
	int ownerDrawFlags;							// show flags for ownerdraw items
  float borderSize;               // 
  int flags;                      // visible, focus, mouseover, cursor
  Rectangle rectEffects;          // for various effects
  Rectangle rectEffects2;         // for various effects
  int offsetTime;                 // time based value for various effects
  int nextTime;                   // time next effect should cycle
  vec4_t foreColor;               // text color
  vec4_t backColor;               // border color
  vec4_t borderColor;             // border color
  vec4_t outlineColor;            // border color
  qhandle_t background;           // background asset  
};

typedef windowDef_t Window;

struct colorRangeDef_t {
	vec4_t	color;
	float		low;
	float		high;
};

// FIXME: combine flags into bitfields to save space
// FIXME: consolidate all of the common stuff in one structure for menus and items
// THINKABOUTME: is there any compelling reason not to have items contain items
// and do away with a menu per say.. major issue is not being able to dynamically allocate 
// and destroy stuff.. Another point to consider is adding an alloc free call for vm's and have 
// the engine just allocate the pool for it based on a cvar
// many of the vars are re-used for different item types, as such they are not always named appropriately
// the benefits of c++ in DOOM will greatly help crap like this
// FIXME: need to put a type ptr that points to specific type info per type
// 
inline constexpr int MAX_LB_COLUMNS = 16;

struct columnInfo_s {
	int pos;
	int width;
	int maxChars;
};
using columnInfo_t = columnInfo_s;

struct listBoxDef_s {
	int startPos;
	int endPos;
	int drawPadding;
	int cursorPos;
	float elementWidth;
	float elementHeight;
	int elementStyle;
	int numColumns;
	columnInfo_t columnInfo[MAX_LB_COLUMNS];
	const char *doubleClick;
	bool notselectable;
	bool flat;				// flat list style, see ui_lists.cpp
};
using listBoxDef_t = listBoxDef_s;

struct editFieldDef_s {
  float minVal;                  //	edit field limits
  float maxVal;                  //
  float defVal;                  //
	float range;									 // 
  int maxChars;                  // for edit fields
  int maxPaintChars;             // for edit fields
	int paintOffset;							 // 
};
using editFieldDef_t = editFieldDef_s;

inline constexpr int MAX_MULTI_CVARS = 32;
inline constexpr int MAX_MULTI_LIST = 1024;		// most characters in a list of choices read from a cvar

struct multiDef_s {
	const char *cvarList[MAX_MULTI_CVARS];
	const char *cvarStr[MAX_MULTI_CVARS];
	float cvarValue[MAX_MULTI_CVARS];
	int count;
	bool strDef;
	const char *listCvar;	// cvar that holds the choices as name\value\name\value
	char *listed;			// copy of the text in listCvar, cut into single choices
};
using multiDef_t = multiDef_s;

struct modelDef_s {
	int angle;
	vec3_t origin;
	float fov_x;
	float fov_y;
	int rotationSpeed;
};
using modelDef_t = modelDef_s;

inline constexpr int CVAR_ENABLE = 0x00000001;
inline constexpr int CVAR_DISABLE = 0x00000002;
inline constexpr int CVAR_SHOW = 0x00000004;
inline constexpr int CVAR_HIDE = 0x00000008;

struct itemDef_t 
{
  Window window;                 // common positional, border, style, layout info
  Rectangle textRect;            // rectangle the text ( if any ) consumes     
  int type;                      // text, button, radiobutton, checkbox, textfield, listbox, combo
  int alignment;                 // left center right
  int textalignment;             // ( optional ) alignment for text within rect based on text width
  float textalignx;              // ( optional ) text alignment x coord
  float textaligny;              // ( optional ) text alignment x coord
  float textscale;               // scale percentage from 72pts
  int textStyle;                 // ( optional ) style, normal and shadowed are it for now
  const char *text;              // display text
  void *parent;                  // menu owner
  qhandle_t asset;               // handle to asset
  const char *mouseEnterText;    // mouse enter script
  const char *mouseExitText;     // mouse exit script
  const char *mouseEnter;        // mouse enter script
  const char *mouseExit;         // mouse exit script 
  const char *action;            // select script
  const char *onFocus;           // select script
  const char *leaveFocus;        // select script
  const char *cvar;              // associated cvar 
  const char *cvarTest;          // associated cvar for enable actions
	const char *enableCvar;			   // enable, disable, show, or hide based on value, this can contain a list
	int cvarFlags;								 //	what type of action to take on cvarenables
  sfxHandle_t focusSound;
	int numColors;								 // number of color ranges
	colorRangeDef_t colorRanges[MAX_COLOR_RANGES];
	float special;								 // used for feeder id's etc.. diff per type
  int cursorPos;                 // cursor position in characters
  int hoverFlags;                // HOVER_* flags, which of the hover colours are set
  vec4_t hoverBackColor;         // colours while the pointer or focus is on the item
  vec4_t hoverForeColor;
  vec4_t hoverBorderColor;
  float hoverAmount;             // 0 = normal colours, 1 = hover colours
  float controlWidth;            // width of the control in menu units, 0 = the item has none
  int controlKind;               // CONTROL_*, how the choices are shown
  float controlAmount;           // position of a switch's knob, 0 = off, 1 = on
  float controlStep;             // amount a counter changes per click
  const char *zeroText;          // text a counter shows for 0
  const char *description;       // second, fainter line under a row's label
  bool centreText;               // centre the text horizontally and vertically
  bool rowLine;                  // thin line under the row
  const char *tabCvar;           // click sets this cvar
  const char *tabValue;
  const char *opens;             // click opens this menu
  const char *containerName;     // name of the item this one is laid out in
  itemDef_t *container;
  int layoutKind;                // LAYOUT_*, how this item arranges the items in it
  float layoutGap;               // space between the items in it, in menu units
  float layoutPad;               // space between its edge and the items in it, in menu units
  bool layoutScroll;             // scrolls when the items in it do not fit
  bool clipped;                  // scrolled out of view: not drawn, cannot be clicked
  int scrollFirst;               // index of the first visible item
  int scrollMax;                 // largest value of scrollFirst
  bool layoutHasBar;
  rectDef_t layoutBar;           // area the scroll bar moves in
  rectDef_t layoutThumb;
	void *typeData;								 // type specific data ptr's	
};

struct menuDef_t {
  Window window;
  const char  *font;								// font
  int fullScreen;							// FULLSCREEN_*
  float designW, designH;					// size of the menu's own coordinate space, 0 = the standard 640x480 space
  int anchorH, anchorV;						// ANCHOR_*, where the menu is placed on a wider or taller display
  vec4_t controlBackColor;						// inside of the controls
  vec4_t controlLineColor;						// edge of the controls
  vec4_t controlAccentColor;					// chosen or active part of a control
  vec4_t controlOnAccentColor;					// text on controlAccentColor
  bool hasLayout;								// at least one item is laid out by a container
  int fadeInTime;								// msec to fade in when opened, 0 = no fade
  int openTime;									// msec, time the menu was last opened
  int itemCount;										// number of items;
  int fontIndex;										// 
  int cursorItem;										// which item as the cursor
	int fadeCycle;										//
	float fadeClamp;									//
	float fadeAmount;									//
  const char *onOpen;								// run when the menu is first opened
  const char *onClose;							// run when the menu is closed
  const char *onESC;								// run when the menu is closed
	const char *soundName;						// background loop sound for menu

  vec4_t focusColor;								// focus color for items
  vec4_t disableColor;							// focus color for items
  itemDef_t *items[MAX_MENUITEMS];	// items this menu contains   
};

inline constexpr int MAX_FONT_FAMILY_SIZES = 8;
inline constexpr float FONT_UNITS_AT_SCALE_ONE = 48;	// height of text in menu units at a textscale of 1
inline constexpr float FONT_SIZE_SLACK = 0.5f;			// menu units, a font this much smaller than the text is still used

// one font in several sizes, smallest first
struct fontFamily_t
{
	fontInfo_t fonts[MAX_FONT_FAMILY_SIZES];
	int sizes[MAX_FONT_FAMILY_SIZES];
	int count;

	// the smallest font that is big enough, a smaller one looks bad when enlarged
	const fontInfo_t *forScale( float scale ) const
	{
		const float wanted = scale * FONT_UNITS_AT_SCALE_ONE - FONT_SIZE_SLACK;
		for( int i = 0; i < count; i++ )
		{
			if( sizes[i] >= wanted )
				return &fonts[i];
		}
		return count > 0 ? &fonts[count - 1] : nullptr;
	}
};

struct cachedAssets_t
{
  const char *fontStr;
  const char *cursorStr;
  const char *cursorStrWait;
  const char *gradientStr;

  fontInfo_t textFont;
  fontInfo_t smallFont;
  fontInfo_t bigFont;
  fontFamily_t family;		// normal menu text
  fontFamily_t boldFamily;	// bold menu text

  qhandle_t midPanelGfx;
  qhandle_t cursor;
  qhandle_t cursorWait;
  qhandle_t gradientBar;
  qhandle_t verticalGradient;
  qhandle_t scrollBarArrowUp;
  qhandle_t scrollBarArrowDown;
  qhandle_t scrollBarArrowLeft;
  qhandle_t scrollBarArrowRight;
  qhandle_t scrollBar;
  qhandle_t scrollBarThumb;
  qhandle_t buttonMiddle;
  qhandle_t buttonInside;
  qhandle_t solidBox;
  qhandle_t sliderBar;
  qhandle_t sliderThumb;
  sfxHandle_t menuEnterSound;
  sfxHandle_t menuExitSound;
  sfxHandle_t menuBuzzSound;
  sfxHandle_t itemFocusSound;
  float fadeClamp;
  int fadeCycle;
  float fadeAmount;
  float shadowX;
  float shadowY;
  vec4_t shadowColor;
  float shadowFadeClamp;
  bool fontRegistered;

  // player settings
  qhandle_t	crosshairShader[NUM_CROSSHAIRS];
};

#endif	// __UI_SHARED_H__
