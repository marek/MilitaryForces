#include "ui_utils.h"
#include "ui_commanddef.h"
#include "ui_hashutils.h"
#include "ui_keywordhash.h"
#include "ui_controls.h"
#include "ui_itemcapture.h"
#include "ui_precomp.h"
#include "ui_local.h"




static constexpr float OPEN_LINE_H = 3;		// menu units, height of the line under a tab whose menu is open

UI_PrecompilerTools	UI_Utils::precomp_;

UI_Utils::UI_Utils() : 
	menuCount_(0),
	openMenuCount_(0),
	editingField_(false),
	bindItem_(nullptr),
	editItem_(nullptr),
	itemCapture_(nullptr),
	waitingForKey_(false),
	lastListBoxClickTime_(0),
	captureTool_(nullptr),
	debugMode_(false),
	allocPoint_(0),
	outOfMemory_(false),
	strPoolIndex_(0),
	strHandleCount_(0)
{
	bindStatics();
	hashUtils_ = std::make_unique<UI_HashUtils>();
	controlUtils_ = std::make_unique<ControlUtils>();
	// Each command keeps its owning UI_Utils: UI and cgame each have one
	// instance, and a process-wide static would resolve against whichever
	// constructed last (platform-dependent).
	commands_.emplace( "setfocus", std::make_unique<Command_SetFocus>( this ) );
	commands_.emplace( "fadein", std::make_unique<Command_FadeIn>( this ) );
	commands_.emplace( "fadeout", std::make_unique<Command_FadeOut>( this ) );
	commands_.emplace( "show", std::make_unique<Command_Show>( this ) );
	commands_.emplace( "hide", std::make_unique<Command_Hide>( this ) );
	commands_.emplace( "setcolor", std::make_unique<Command_SetColor>( this ) );
	commands_.emplace( "open", std::make_unique<Command_Open>( this ) );
	commands_.emplace( "close", std::make_unique<Command_Close>( this ) );
	commands_.emplace( "setasset", std::make_unique<Command_SetAsset>( this ) );
	commands_.emplace( "setbackground", std::make_unique<Command_SetBackground>( this ) );
	commands_.emplace( "setitemcolor", std::make_unique<Command_SetItemColor>( this ) );
	commands_.emplace( "setplayermodel", std::make_unique<Command_SetPlayerModel>( this ) );
	commands_.emplace( "setplayerhead", std::make_unique<Command_SetPlayerHead>( this ) );
	commands_.emplace( "transition", std::make_unique<Command_Transition>( this ) );
	commands_.emplace( "setcvar", std::make_unique<Command_SetCvar>( this ) );
	commands_.emplace( "exec", std::make_unique<Command_Exec>( this ) );
	commands_.emplace( "play", std::make_unique<Command_Play>( this ) );
	commands_.emplace( "playlooped", std::make_unique<Command_PlayLooped>( this ) );
	commands_.emplace( "orbit", std::make_unique<Command_Orbit>( this ) );

	Vector4Set( colourVector_, 1, 1, 1, 1 );
	colourCharArray_[0] = colourCharArray_[1] = colourCharArray_[2] = colourCharArray_[3] = 255;

	//precomp_ = new UI_PrecompilerTools;
}

UI_Utils::~UI_Utils() 
{

	//delete precomp_;
}

void
UI_Utils::bindStatics()
{
	UI_CaptureBase::setUtils( this );
	UI_HashUtils::setUtils( this );
	ControlUtils::setUtils( this );
}

//void 
//UI_Utils::init_Display( UI_DisplayContext* dc ) 
//{
//	setDisplayContext( dc );
//}

void 
UI_Utils::window_Init( Window *w ) 
{
	memset(w, 0, sizeof(windowDef_t));
	w->borderSize = 1;
	w->foreColor[0] = w->foreColor[1] = w->foreColor[2] = w->foreColor[3] = 1.0;
	w->cinematic = -1;
}


void 
UI_Utils::window_Paint( Window *w, float fadeAmount, float fadeClamp, float fadeCycle ) 
{
	//float bordersize = 0;
	vec4_t color;
	rectDef_t fillRect;

	if ( w == nullptr ) {
		return;
	}

	if (debugMode_) 
	{
		color[0] = color[1] = color[2] = color[3] = 1;
		dc_->drawRect(w->rect.x, w->rect.y, w->rect.w, w->rect.h, 1, color);
	}

	if (w->style == 0 && w->border == 0) 
		return;

	fillRect = w->rect;

	if (w->border != 0) 
	{
		fillRect.x += w->borderSize;
		fillRect.y += w->borderSize;
		fillRect.w -= w->borderSize + 1;
		fillRect.h -= w->borderSize + 1;
	}

	if (w->style == WINDOW_STYLE_FILLED) 
	{
		// box, but possible a shader that needs filled
		if (w->background) 
		{
			fade(&w->flags, &w->backColor[3], fadeClamp, &w->nextTime, fadeCycle, true, fadeAmount);
			dc_->setColor(w->backColor);
			dc_->drawHandlePic(fillRect.x, fillRect.y, fillRect.w, fillRect.h, w->background);
			dc_->setColor(nullptr);
		} 
		else 
		{
			dc_->fillRect(fillRect.x, fillRect.y, fillRect.w, fillRect.h, w->backColor);
		}
	} 
	else if (w->style == WINDOW_STYLE_GRADIENT) 
	{
		gradientBar_Paint(&fillRect, w->backColor);
	} 
    // gradient bar
	else if (w->style == WINDOW_STYLE_SHADER) 
	{
		if (w->flags & WINDOW_FORECOLORSET) 
			dc_->setColor(w->foreColor);
		
		dc_->drawHandlePic(fillRect.x, fillRect.y, fillRect.w, fillRect.h, w->background);
		dc_->setColor(nullptr);
	} 
	else if (w->style == WINDOW_STYLE_CINEMATIC) 
	{
		if (w->cinematic == -1) 
		{
			w->cinematic = dc_->playCinematic(w->cinematicName, fillRect.x, fillRect.y, fillRect.w, fillRect.h);
			if (w->cinematic == -1) 
				w->cinematic = -2;
		} 
		if (w->cinematic >= 0) 
		{
			dc_->runCinematicFrame(w->cinematic);
			dc_->drawCinematic(w->cinematic, fillRect.x, fillRect.y, fillRect.w, fillRect.h);
		}
	}

	if (w->border == WINDOW_BORDER_FULL) 
	{
		dc_->drawRect(w->rect.x, w->rect.y, w->rect.w, w->rect.h, w->borderSize, w->borderColor);
	} 
	else if (w->border == WINDOW_BORDER_HORZ) 
	{
		// top/bottom
		dc_->setColor(w->borderColor);
		dc_->drawTopBottom(w->rect.x, w->rect.y, w->rect.w, w->rect.h, w->borderSize);
  		dc_->setColor( nullptr );
	} 
	else if (w->border == WINDOW_BORDER_VERT) 
	{
		// left right
		dc_->setColor(w->borderColor);
		dc_->drawSides(w->rect.x, w->rect.y, w->rect.w, w->rect.h, w->borderSize);
  		dc_->setColor( nullptr );
	} 
	else if (w->border == WINDOW_BORDER_KCGRADIENT) 
	{
		// this is just two gradient bars along each horz edge
		rectDef_t r = w->rect;
		r.h = w->borderSize;
		gradientBar_Paint(&r, w->borderColor);
		r.y = w->rect.y + w->rect.h - 1;
		gradientBar_Paint(&r, w->borderColor);
	}
}

void
UI_Utils::window_CloseCinematic( windowDef_t *window ) 
{
	if (window->style == WINDOW_STYLE_CINEMATIC && window->cinematic >= 0) 
	{
		dc_->stopCinematic(window->cinematic);
		window->cinematic = -1;
	}
}

void 
UI_Utils::window_CacheContents( windowDef_t *window ) 
{
	if (window) 
	{
		if (window->cinematicName) 
		{
			int cin = dc_->playCinematic(window->cinematicName, 0, 0, 0, 0);
			dc_->stopCinematic(cin);
		}
	}
}

void 
UI_Utils::gradientBar_Paint( rectDef_t *rect, vec4_t color ) 
{
	// gradient bar takes two paints
	dc_->setColor( color );
	dc_->drawHandlePic(rect->x, rect->y, rect->w, rect->h, dc_->assets_.gradientBar);
	dc_->setColor( nullptr );
}

void 
UI_Utils::item_TextColor(itemDef_t *item, vec4_t *newColor) 
{
	vec4_t lowLight;
	menuDef_t *parent = static_cast<menuDef_t*>(item->parent);

	fade( &item->window.flags, &item->window.foreColor[3], parent->fadeClamp, &item->window.nextTime, 
		  parent->fadeCycle, true, parent->fadeAmount );

	if ( item->hoverFlags & HOVER_FORE )
	{
		memcpy(newColor, &item->window.foreColor, sizeof(vec4_t));
	}
	else if ( item->window.flags & WINDOW_HASFOCUS ) 
	{
		lowLight[0] = 0.8 * parent->focusColor[0]; 
		lowLight[1] = 0.8 * parent->focusColor[1]; 
		lowLight[2] = 0.8 * parent->focusColor[2]; 
		lowLight[3] = 0.8 * parent->focusColor[3]; 
		lerpColor(parent->focusColor,lowLight,*newColor,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
	} 
	else if ( item->textStyle == ITEM_TEXTSTYLE_BLINK && !((dc_->realTime_/BLINK_DIVISOR) & 1) ) 
	{
		lowLight[0] = 0.8 * item->window.foreColor[0]; 
		lowLight[1] = 0.8 * item->window.foreColor[1]; 
		lowLight[2] = 0.8 * item->window.foreColor[2]; 
		lowLight[3] = 0.8 * item->window.foreColor[3]; 
		lerpColor(item->window.foreColor,lowLight,*newColor,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
	} 
	else 
	{
		memcpy(newColor, &item->window.foreColor, sizeof(vec4_t));
		// items can be enabled and disabled based on cvars
	}

	if ( item->enableCvar && *item->enableCvar && item->cvarTest && *item->cvarTest ) 
	{
		if (item->cvarFlags & (CVAR_ENABLE | CVAR_DISABLE) && !item_EnableShowViaCvar(item, CVAR_ENABLE)) 
			memcpy(newColor, &parent->disableColor, sizeof(vec4_t));
	}
}

bool 
UI_Utils::item_EnableShowViaCvar(itemDef_t *item, int flag) 
{
	char script[1024], *p;
	memset(script, 0, sizeof(script));
	if (item && item->enableCvar && *item->enableCvar && item->cvarTest && *item->cvarTest) 
	{
		char buff[1024];
		dc_->getCVarString(item->cvarTest, buff, sizeof(buff));

		Q_strcat(script, 1024, item->enableCvar);
		p = script;
		while (true) 
		{
			const char *val;
			// expect value then ; or NULL, NULL ends list
			if (!string_Parse(&p, &val)) 
			{
				return (item->cvarFlags & flag) ? false : true;
			}

			if (val[0] == ';' && val[1] == '\0')
				continue;
			
			// enable it if any of the values are true
			if (item->cvarFlags & flag) 
			{
				if (Q_stricmp(buff, val) == 0) 
				{
					return true;
				}
			} 
			else 
			{
				// disable it if any of the values are true
				if (Q_stricmp(buff, val) == 0) 
				{
					return false;
				}
			}
	    }
		return (item->cvarFlags & flag) ? false : true;
	}
	return true;
}

// will optionaly set focus to this item 
bool 
UI_Utils::item_SetFocus(itemDef_t *item, float x, float y) 
{
	int i;
	itemDef_t *oldFocus;
	sfxHandle_t *sfx = &dc_->assets_.itemFocusSound;
	bool playSound = false;
	menuDef_t *parent; // bk001206: = (menuDef_t*)item->parent;

	// sanity check, non-null, not a decoration or a container and does not already have the focus
	if ( item == nullptr || item->layoutKind != LAYOUT_NONE || (item->window.flags & WINDOW_DECORATION) || (item->window.flags & WINDOW_HASFOCUS) ||
		!(item->window.flags & WINDOW_VISIBLE)) 
	{
		return false;
	}

	// bk001206 - this can be NULL.
	parent = static_cast<menuDef_t*>(item->parent); 
      
	// items can be enabled and disabled based on cvars
	if (item->cvarFlags & (CVAR_ENABLE | CVAR_DISABLE) && !item_EnableShowViaCvar(item, CVAR_ENABLE))
		return false;

	if (item->cvarFlags & (CVAR_SHOW | CVAR_HIDE) && !item_EnableShowViaCvar(item, CVAR_SHOW)) 
		return false;

	oldFocus = menu_ClearFocus(reinterpret_cast<menuDef_t*>(item->parent));

	if ( item->type == ITEM_TYPE_TEXT ) 
	{
		rectDef_t r;
		r = item->textRect;
		r.y -= r.h;
		if( rect_ContainsPoint(&r, x, y) ) 
		{
			item->window.flags |= WINDOW_HASFOCUS;
			if (item->focusSound) 
				sfx = &item->focusSound;

			playSound = true;
		} 
		else 
		{
			if (oldFocus) 
			{
				oldFocus->window.flags |= WINDOW_HASFOCUS;
				if (oldFocus->onFocus) 
					item_RunScript(oldFocus, oldFocus->onFocus);
			}
		}
	} 
	else 
	{
	    item->window.flags |= WINDOW_HASFOCUS;
		if (item->onFocus) 
			item_RunScript(item, item->onFocus);

		if (item->focusSound) 
			sfx = &item->focusSound;

		playSound = true;
	}

	if (playSound && sfx) 
		dc_->startLocalSound( *sfx, CHAN_LOCAL_SOUND );

	for (i = 0; i < parent->itemCount; i++) 
	{
		if (parent->items[i] == item) 
		{
			parent->cursorItem = i;
			break;
		}
	}

	return true;
}

void 
UI_Utils::item_RunScript(itemDef_t *item, const char *s) 
{
	char script[1024], *p;
	bool bRan;
	memset(script, 0, sizeof(script));
	if (item && s && s[0]) 
	{
		Q_strcat(script, 1024, s);
		p = script;
		while (true) 
		{
			const char *command;
			// expect command then arguments, ; ends command, NULL ends script
			if (!string_Parse(&p, &command)) 
				return;
      
			if (command[0] == ';' && command[1] == '\0')
				continue;

			bRan = false;
//			for (i = 0; i < scriptCommandCount; i++) 
//			{
//				if (Q_stricmp(command, commandList[i].name) == 0) 
//				{
//					(commandList[i].handler(item, &p));
//					bRan = true;
//					break;
//				}
//			}
			CommandMapIter it = commands_.find(std::string_view(command));
			if( it != commands_.end() )
			{
				it->second->handler(item, &p);
				bRan = true;
			}

			// not in our auto list, pass to handler
			if (!bRan) 
			{
				dc_->runScript(&p);
			}
		}
	}
}

void 
UI_Utils::item_UpdatePosition( itemDef_t *item ) 
{
	float x, y;
	menuDef_t *menu;
  
	if (item == nullptr || item->parent == nullptr) 
	    return;

	menu = reinterpret_cast<menuDef_t*>(item->parent);

	x = menu->window.rect.x;
	y = menu->window.rect.y;
  
	if (menu->window.border != 0) 
	{
		x += menu->window.borderSize;
		y += menu->window.borderSize;
	}

	item_SetScreenCoords(item, x, y);
}


void 
UI_Utils::item_SetScreenCoords( itemDef_t *item, float x, float y )
{
	if (item == nullptr) 
		return;

	if (item->window.border != 0) 
	{
		x += item->window.borderSize;
		y += item->window.borderSize;
	}

	item->window.rect.x = x + item->window.rectClient.x;
	item->window.rect.y = y + item->window.rectClient.y;
	item->window.rect.w = item->window.rectClient.w;
	item->window.rect.h = item->window.rectClient.h;

	// force the text rects to recompute
	item->textRect.w = 0;
	item->textRect.h = 0;
}

rectDef_t*
UI_Utils::item_CorrectedTextRect(itemDef_t *item) 
{
	static rectDef_t rect;
	memset(&rect, 0, sizeof(rectDef_t));
	if (item) 
	{
		rect = item->textRect;
		if (rect.w) 
		{
			rect.y -= rect.h;
		}
	}
	return &rect;
}

bool 
UI_Utils::item_Parse( int handle, itemDef_t *item )
{
	bindStatics();

	UI_PrecompilerTools::PC_Token token;
//	keywordHash_t *key;

	if (!precomp_.readTokenHandle(handle, &token))
		return false;

	if (*token.string_ != '{')
		return false;

	while ( true ) 
	{
		if (!precomp_.readTokenHandle(handle, &token)) 
		{
			pc_SourceError(handle, "end of file inside menu item\n");
			return false;
		}

		if (*token.string_ == '}')
			return true;

		KeywordHash* key = hashUtils_->findItemKeyword( token.string_ );
		if (!key) 
		{
			pc_SourceError(handle, "unknown menu item keyword %s", token.string_);
			continue;
		}
		if ( !key->func(item, handle) ) 
		{
			pc_SourceError(handle, "couldn't parse menu item keyword %s", token.string_);
			return false;
		}
	}
	return false; 	// bk001205 - LCC missing return value
}

void 
UI_Utils::item_InitControls( itemDef_t *item ) 
{
	if (item == nullptr) {
		return;
	}
	if (item->type == ITEM_TYPE_LISTBOX) {
		listBoxDef_t *listPtr = static_cast<listBoxDef_t*>(item->typeData);
		item->cursorPos = 0;
		if (listPtr) {
			listPtr->cursorPos = 0;
			listPtr->startPos = 0;
			listPtr->endPos = 0;
			listPtr->cursorPos = 0;
		}
	}
}

void UI_Utils::item_ValidateTypeData(itemDef_t *item) 
{
	if (item->typeData)
		return;

	if( item->type == ITEM_TYPE_LISTBOX ) 
	{
		item->typeData = alloc(sizeof(listBoxDef_t));
		memset( item->typeData, 0, sizeof(listBoxDef_t) );
	} 
	else if( item->type == ITEM_TYPE_EDITFIELD || item->type == ITEM_TYPE_NUMERICFIELD || 
			 item->type == ITEM_TYPE_YESNO || item->type == ITEM_TYPE_BIND || 
			 item->type == ITEM_TYPE_SLIDER || item->type == ITEM_TYPE_TEXT ) 
	{
		item->typeData = alloc(sizeof(editFieldDef_t));
		memset(item->typeData, 0, sizeof(editFieldDef_t));
		if( item->type == ITEM_TYPE_EDITFIELD ) 
		{
			if (!(static_cast<editFieldDef_t *>(item->typeData))->maxPaintChars) 
			{
				(static_cast<editFieldDef_t *>(item->typeData))->maxPaintChars = MAX_EDITFIELD;
			}
		}
	} 
	else if (item->type == ITEM_TYPE_MULTI) 
	{
		item->typeData = alloc(sizeof(multiDef_t));
		*static_cast<multiDef_t*>(item->typeData) = {};
	} 
	else if (item->type == ITEM_TYPE_MODEL) 
	{
		item->typeData = alloc(sizeof(modelDef_t));
	}
}


static float easeInOut( float t )
{
	if( t <= 0 )
		return 0;
	if( t >= 1 )
		return 1;
	return t * t * ( 3.0f - 2.0f * t );
}

// Paints an item and fades it to its hover colours while the pointer or focus is on it.
void 
UI_Utils::item_Paint(itemDef_t *item) 
{
	if (item == nullptr || item->clipped) 
		return;

	if( item_OpensOwnMenu( item ) )
	{
		const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
		const rectDef_t &r = item->window.rect;
		vec4_t fore;
		memcpy( fore, item->window.foreColor, sizeof(vec4_t) );
		memcpy( item->window.foreColor, menu->controlAccentColor, sizeof(vec4_t) );
		item_PaintBody( item );
		memcpy( item->window.foreColor, fore, sizeof(vec4_t) );
		dc_->fillRect( r.x, r.y + r.h - OPEN_LINE_H, r.w, OPEN_LINE_H, menu->controlAccentColor );
		return;
	}

	if( item_TabChosen( item ) )
	{
		const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
		vec4_t back, fore;
		memcpy( back, item->window.backColor, sizeof(vec4_t) );
		memcpy( fore, item->window.foreColor, sizeof(vec4_t) );
		memcpy( item->window.backColor, menu->controlAccentColor, sizeof(vec4_t) );
		memcpy( item->window.foreColor, menu->controlOnAccentColor, sizeof(vec4_t) );
		item_PaintBody( item );
		memcpy( item->window.backColor, back, sizeof(vec4_t) );
		memcpy( item->window.foreColor, fore, sizeof(vec4_t) );
		return;
	}

	if( !item->hoverFlags )
	{
		item_PaintBody( item );
		return;
	}

	const bool on = pointerLed_ ? ( item->window.flags & WINDOW_MOUSEOVER ) != 0
		: ( item->window.flags & WINDOW_HASFOCUS ) != 0;
	const float step = dc_->frameTime_ / HOVER_MSEC;
	item->hoverAmount += on ? step : -step;
	if( item->hoverAmount < 0 )
		item->hoverAmount = 0;
	else if( item->hoverAmount > 1 )
		item->hoverAmount = 1;

	vec4_t back, fore, border;
	memcpy( back, item->window.backColor, sizeof(vec4_t) );
	memcpy( fore, item->window.foreColor, sizeof(vec4_t) );
	memcpy( border, item->window.borderColor, sizeof(vec4_t) );

	const float t = easeInOut( item->hoverAmount );
	if( item->hoverFlags & HOVER_BACK )
		lerpColor( back, item->hoverBackColor, item->window.backColor, t );
	if( item->hoverFlags & HOVER_FORE )
		lerpColor( fore, item->hoverForeColor, item->window.foreColor, t );
	if( item->hoverFlags & HOVER_BORDER )
		lerpColor( border, item->hoverBorderColor, item->window.borderColor, t );

	item_PaintBody( item );

	memcpy( item->window.backColor, back, sizeof(vec4_t) );
	memcpy( item->window.foreColor, fore, sizeof(vec4_t) );
	memcpy( item->window.borderColor, border, sizeof(vec4_t) );
}

void 
UI_Utils::item_PaintBody(itemDef_t *item) 
{
	vec4_t red;
	menuDef_t *parent = static_cast<menuDef_t*>(item->parent);
	red[0] = red[3] = 1;
	red[1] = red[2] = 0;

	if (item == nullptr) 
		return;
 
	if (item->window.flags & WINDOW_ORBITING) 
	{
		if (dc_->realTime_ > item->window.nextTime) 
		{
			float rx, ry, a, c, s, w, h;
      
			item->window.nextTime = dc_->realTime_ + item->window.offsetTime;
			// translate
			w = item->window.rectClient.w / 2;
			h = item->window.rectClient.h / 2;
			rx = item->window.rectClient.x + w - item->window.rectEffects.x;
			ry = item->window.rectClient.y + h - item->window.rectEffects.y;
			a = 3 * std::numbers::pi_v<float> / 180;
  			c = cos(a);
			s = sin(a);
			item->window.rectClient.x = (rx * c - ry * s) + item->window.rectEffects.x - w;
			item->window.rectClient.y = (rx * s + ry * c) + item->window.rectEffects.y - h;
			item_UpdatePosition(item);
		}
	}

	if (item->window.flags & WINDOW_INTRANSITION) 
	{
		if (dc_->realTime_ > item->window.nextTime) 
		{
			int done = 0;
			item->window.nextTime = dc_->realTime_ + item->window.offsetTime;
			// transition the x,y
			if (item->window.rectClient.x == item->window.rectEffects.x) 
			{
				done++;
			} 
			else 
			{
				if (item->window.rectClient.x < item->window.rectEffects.x) 
				{
					item->window.rectClient.x += item->window.rectEffects2.x;
					if (item->window.rectClient.x > item->window.rectEffects.x) 
					{
						item->window.rectClient.x = item->window.rectEffects.x;
						done++;
					}
				} 
				else 
				{
					item->window.rectClient.x -= item->window.rectEffects2.x;
					if (item->window.rectClient.x < item->window.rectEffects.x) 
					{
						item->window.rectClient.x = item->window.rectEffects.x;
						done++;
					}
				}
			}
			if (item->window.rectClient.y == item->window.rectEffects.y) 
			{
				done++;
			}
			else 
			{
				if (item->window.rectClient.y < item->window.rectEffects.y) 
				{
					item->window.rectClient.y += item->window.rectEffects2.y;
					if (item->window.rectClient.y > item->window.rectEffects.y) 
					{
						item->window.rectClient.y = item->window.rectEffects.y;
						done++;
					}
				} 
				else 
				{
					item->window.rectClient.y -= item->window.rectEffects2.y;
					if (item->window.rectClient.y < item->window.rectEffects.y) 
					{
						item->window.rectClient.y = item->window.rectEffects.y;
						done++;
					}
				}
			}
			if (item->window.rectClient.w == item->window.rectEffects.w) {
				done++;
			} 
			else 
			{
				if (item->window.rectClient.w < item->window.rectEffects.w) 
				{
					item->window.rectClient.w += item->window.rectEffects2.w;
					if (item->window.rectClient.w > item->window.rectEffects.w) 
					{
						item->window.rectClient.w = item->window.rectEffects.w;
						done++;
					}
				} 
				else 
				{
					item->window.rectClient.w -= item->window.rectEffects2.w;
					if (item->window.rectClient.w < item->window.rectEffects.w) 
					{
						item->window.rectClient.w = item->window.rectEffects.w;
						done++;
					}
				}
			}
			if (item->window.rectClient.h == item->window.rectEffects.h) 
			{
				done++;
			} 
			else 
			{
				if (item->window.rectClient.h < item->window.rectEffects.h) 
				{
					item->window.rectClient.h += item->window.rectEffects2.h;
					if (item->window.rectClient.h > item->window.rectEffects.h) 
					{
						item->window.rectClient.h = item->window.rectEffects.h;
						done++;
					}
				} 
				else 
				{
					item->window.rectClient.h -= item->window.rectEffects2.h;
					if (item->window.rectClient.h < item->window.rectEffects.h) 
					{
						item->window.rectClient.h = item->window.rectEffects.h;
						done++;
					}
				}
			}

			item_UpdatePosition(item);

			if (done == 4) 
			{
				item->window.flags &= ~WINDOW_INTRANSITION;
			}
		}
	}

	if (item->window.ownerDrawFlags )//&& gDC->ownerDrawVisible) 
	{
		if (!dc_->ownerDrawVisible(item->window.ownerDrawFlags)) 
		{
			item->window.flags &= ~WINDOW_VISIBLE;
		} 
		else 
		{
			item->window.flags |= WINDOW_VISIBLE;
		}
	}

	if (item->cvarFlags & (CVAR_SHOW | CVAR_HIDE)) 
	{
		if (!item_EnableShowViaCvar(item, CVAR_SHOW)) 
		{
			return;
		}
	}

	if (item->window.flags & WINDOW_TIMEDVISIBLE) 
	{
	}

	if (!(item->window.flags & WINDOW_VISIBLE)) 
	{
		return;
	}

	dc_->boldText_ = ( item->window.flags & WINDOW_BOLD ) != 0;

	// paint the rect first.. 
	dc_->spaceFill_ = ( item->window.flags & WINDOW_FILL ) != 0;
	dc_->spaceFillHeight_ = ( item->window.flags & WINDOW_FILL_HEIGHT ) != 0;
	window_Paint(&item->window, parent->fadeAmount , parent->fadeClamp, parent->fadeCycle);
	dc_->spaceFill_ = false;
	dc_->spaceFillHeight_ = false;

	if (debugMode_) 
	{
		vec4_t color;
		rectDef_t *r = item_CorrectedTextRect(item);
		color[1] = color[3] = 1;
		color[0] = color[2] = 0;
		dc_->drawRect(r->x, r->y, r->w, r->h, 1, color);
	}

	//DC->drawRect(item->window.rect.x, item->window.rect.y, item->window.rect.w, item->window.rect.h, 1, red);

	switch (item->type) 
	{
    case ITEM_TYPE_OWNERDRAW:
		item_OwnerDraw_Paint(item);
		break;
    case ITEM_TYPE_TEXT:
    case ITEM_TYPE_BUTTON:
		item_Text_Paint(item);
		break;
    case ITEM_TYPE_RADIOBUTTON:
		break;
    case ITEM_TYPE_CHECKBOX:
		break;
    case ITEM_TYPE_EDITFIELD:
    case ITEM_TYPE_NUMERICFIELD:
		item_TextField_Paint(item);
		break;
    case ITEM_TYPE_COMBO:
		break;
    case ITEM_TYPE_LISTBOX:
		item_ListBox_Paint(item);
		break;
    //case ITEM_TYPE_IMAGE:
    //  Item_Image_Paint(item);
    //  break;
    case ITEM_TYPE_MODEL:
		item_Model_Paint(item);
		break;
    case ITEM_TYPE_YESNO:
		item_YesNo_Paint(item);
		break;
    case ITEM_TYPE_MULTI:
		item_Multi_Paint(item);
		break;
    case ITEM_TYPE_BIND:
		item_Bind_Paint(item);
		break;
    case ITEM_TYPE_SLIDER:
		item_Slider_Paint(item);
		break;
    default:
		break;
	}
	item_Row_PaintExtras( item );
}

void
UI_Utils::item_OwnerDraw_Paint( itemDef_t *item ) 
{
	 menuDef_t *parent;

	if (item == nullptr) 
		return;
	
	parent = static_cast<menuDef_t*>(item->parent);

	//if (gDC->ownerDrawItem) 
	//{
		vec4_t color, lowLight;
		//menuDef_t *parent = (menuDef_t*)item->parent;
		fade(&item->window.flags, &item->window.foreColor[3], parent->fadeClamp, &item->window.nextTime, 
			parent->fadeCycle, true, parent->fadeAmount);
		memcpy(&color, &item->window.foreColor, sizeof(color));
		//if (item->numColors > 0 && gDC->getValue) 
		//{
		//	// if the value is within one of the ranges then set color to that, otherwise leave at default
		//	int i;
		//	float f = gDC->getValue(item->window.ownerDraw);
		//	for (i = 0; i < item->numColors; i++) 
		//	{
		//		if (f >= item->colorRanges[i].low && f <= item->colorRanges[i].high) 
		//		{
		//			memcpy(&color, &item->colorRanges[i].color, sizeof(color));
		//			break;
		//		}
		//	}
		//}

		if (item->window.flags & WINDOW_HASFOCUS) 
		{
			lowLight[0] = 0.8 * parent->focusColor[0]; 
			lowLight[1] = 0.8 * parent->focusColor[1]; 
			lowLight[2] = 0.8 * parent->focusColor[2]; 
			lowLight[3] = 0.8 * parent->focusColor[3]; 
			lerpColor(parent->focusColor,lowLight,color,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
		} 
		else if (item->textStyle == ITEM_TEXTSTYLE_BLINK && !((dc_->realTime_/BLINK_DIVISOR) & 1)) 
		{
			lowLight[0] = 0.8 * item->window.foreColor[0]; 
			lowLight[1] = 0.8 * item->window.foreColor[1]; 
			lowLight[2] = 0.8 * item->window.foreColor[2]; 
			lowLight[3] = 0.8 * item->window.foreColor[3]; 
			lerpColor(item->window.foreColor,lowLight,color,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
		}

		if (item->cvarFlags & (CVAR_ENABLE | CVAR_DISABLE) && !item_EnableShowViaCvar(item, CVAR_ENABLE)) 
		{
			memcpy(color, parent->disableColor, sizeof(vec4_t)); // bk001207 - FIXME: Com_Memcpy
		}
	
		if (item->text)
		{
			item_Text_Paint(item);
			if( item->text[0] )
			{
				// +8 is an offset kludge to properly align owner draw items that have text combined with them
				dc_->ownerDrawItem(item->textRect.x + item->textRect.w + 8, item->window.rect.y, item->window.rect.w, 
					item->window.rect.h, 0, item->textaligny, item->window.ownerDraw, item->window.ownerDrawFlags, 
					item->alignment, item->special, item->textscale, color, item->window.background, 
					item->textStyle, item );
			}
			else
			{
				dc_->ownerDrawItem(item->textRect.x + item->textRect.w, item->window.rect.y, item->window.rect.w, 
					item->window.rect.h, 0, item->textaligny, item->window.ownerDraw, item->window.ownerDrawFlags, 
					item->alignment, item->special, item->textscale, color, item->window.background, 
					item->textStyle, item );
			}
		}
		else
		{
			dc_->ownerDrawItem(item->window.rect.x, item->window.rect.y, item->window.rect.w, item->window.rect.h, 
				item->textalignx, item->textaligny, item->window.ownerDraw, item->window.ownerDrawFlags, 
				item->alignment, item->special, item->textscale, color, item->window.background, 
				item->textStyle, item );
		}
	//}
}

void 
UI_Utils::item_Text_Paint(itemDef_t *item) 
{
	char text[1024];
	const char *textPtr;
	int height, width;
	vec4_t color;

	if (item->window.flags & WINDOW_WRAPPED) 
	{
		item_Text_Wrapped_Paint(item);
		return;
	}
	if (item->window.flags & WINDOW_AUTOWRAPPED) 
	{
		item_Text_AutoWrapped_Paint(item);
		return;
	}

	if (item->text == nullptr) 
	{
		if (item->cvar == nullptr)
		{
			return;
		}
		else 
		{
			dc_->getCVarString(item->cvar, text, sizeof(text));
			textPtr = text;
		}
	}
	else 
	{
		textPtr = item->text;
	}

	// this needs to go here as it sets extents for cvar types as well
	item_SetTextExtents(item, &width, &height, textPtr);

	if (*textPtr == '\0') {
		return;
	}


	item_TextColor(item, &color);

	dc_->drawText(item->textRect.x, item->textRect.y, item->textscale, color, textPtr, 0, 0, item->textStyle);
}


void 
UI_Utils::item_Text_AutoWrapped_Paint( itemDef_t *item ) 
{
	char text[1024];
	const char *p, *textPtr, *newLinePtr;
	char buff[1024];
	int width, height, len, textWidth, newLine, newLineWidth;
	float y;
	vec4_t color;

	textWidth = 0;
	newLinePtr = nullptr;

	if (item->text == nullptr) 
	{
		if (item->cvar == nullptr) 
			return;
		else 
		{
			dc_->getCVarString(item->cvar, text, sizeof(text));
			textPtr = text;
		}
	}
	else 
	{
		textPtr = item->text;
	}
	if (*textPtr == '\0') 
		return;

	item_TextColor(item, &color);
	item_SetTextExtents(item, &width, &height, textPtr);

	y = item->textaligny;
	len = 0;
	buff[0] = '\0';
	newLine = 0;
	newLineWidth = 0;
	p = textPtr;
	while (p) 
	{
		if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\0') 
		{
			newLine = len;
			newLinePtr = p+1;
			newLineWidth = textWidth;
		}
		textWidth = dc_->textWidth(buff, item->textscale, 0);
		if ( (newLine && textWidth > item->window.rect.w) || *p == '\n' || *p == '\0') 
		{
			if (len) 
			{
				if (item->textalignment == ITEM_ALIGN_LEFT) 
					item->textRect.x = item->textalignx;
				else if (item->textalignment == ITEM_ALIGN_RIGHT) 
					item->textRect.x = item->textalignx - newLineWidth;
				else if (item->textalignment == ITEM_ALIGN_CENTER) 
					item->textRect.x = item->textalignx - newLineWidth / 2;

				item->textRect.y = y;
				toWindowCoords(&item->textRect.x, &item->textRect.y, &item->window);
				//
				buff[newLine] = '\0';
				dc_->drawText(item->textRect.x, item->textRect.y, item->textscale, color, buff, 0, 0, item->textStyle);
			}
			if (*p == '\0') 
				break;

			//
			y += height + 5;
			p = newLinePtr;
			len = 0;
			newLine = 0;
			newLineWidth = 0;
			continue;
		}
		buff[len++] = *p++;
		buff[len] = '\0';
	}
}

void
UI_Utils::item_TextField_Paint( itemDef_t *item ) 
{
	if( item->controlWidth > 0 )
	{
		item_TextBox_Paint( item );
		return;
	}

	char buff[1024];
	vec4_t newColor, lowLight;
	int offset;
	menuDef_t *parent = static_cast<menuDef_t*>(item->parent);
	editFieldDef_t *editPtr = static_cast<editFieldDef_t*>(item->typeData);

	item_Text_Paint(item);

	buff[0] = '\0';

	if (item->cvar) 
	{
		dc_->getCVarString(item->cvar, buff, sizeof(buff));
	} 

	parent = static_cast<menuDef_t*>(item->parent);

	if (item->window.flags & WINDOW_HASFOCUS) 
	{
		lowLight[0] = 0.8 * parent->focusColor[0]; 
		lowLight[1] = 0.8 * parent->focusColor[1]; 
		lowLight[2] = 0.8 * parent->focusColor[2]; 
		lowLight[3] = 0.8 * parent->focusColor[3]; 
		lerpColor(parent->focusColor,lowLight,newColor,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
	} 
	else 
	{
		memcpy(&newColor, &item->window.foreColor, sizeof(vec4_t));
	}

	offset = (item->text && *item->text) ? 8 : 0;
	if ((item->window.flags & WINDOW_HASFOCUS) && editingField_) 
	{
		char cursor = dc_->getOverstrikeMode() ? '_' : '|';
		dc_->drawTextWithCursor(item->textRect.x + item->textRect.w + offset, item->textRect.y, item->textscale, 
			newColor, buff + editPtr->paintOffset, item->cursorPos - editPtr->paintOffset , cursor, 
			editPtr->maxPaintChars, item->textStyle);
	} 
	else 
	{
		dc_->drawText(item->textRect.x + item->textRect.w + offset, item->textRect.y, item->textscale, newColor, 
			buff + editPtr->paintOffset, 0, editPtr->maxPaintChars, item->textStyle);
	}

}

void 
UI_Utils::item_ListBox_Paint( itemDef_t *item ) 
{
	float x, y, size, count, i, thumb;
	qhandle_t image;
	qhandle_t optionalImage;
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>(item->typeData);

	if( listPtr->flat )
	{
		item_FlatList_Paint( item );
		return;
	}

	// the listbox is horizontal or vertical and has a fixed size scroll bar going either direction
	// elements are enumerated from the DC and either text or image handles are acquired from the DC as well
	// textscale is used to size the text, textalignx and textaligny are used to size image elements
	// there is no clipping available so only the last completely visible item is painted
	count = dc_->feederCount(item->special);
	// default is vertical if horizontal flag is not here
	if (item->window.flags & WINDOW_HORIZONTAL) 
	{
		// draw scrollbar in bottom of the window
		// bar
		x = item->window.rect.x + 1;
		y = item->window.rect.y + item->window.rect.h - SCROLLBAR_SIZE - 1;
		dc_->drawHandlePic(x, y, SCROLLBAR_SIZE, SCROLLBAR_SIZE, dc_->assets_.scrollBarArrowLeft);
		x += SCROLLBAR_SIZE - 1;
		size = item->window.rect.w - (SCROLLBAR_SIZE * 2);
		dc_->drawHandlePic(x, y, size+1, SCROLLBAR_SIZE, dc_->assets_.scrollBar);
		x += size - 1;
		dc_->drawHandlePic(x, y, SCROLLBAR_SIZE, SCROLLBAR_SIZE, dc_->assets_.scrollBarArrowRight);
		// thumb
		thumb = item_ListBox_ThumbDrawPosition(item);//Item_ListBox_ThumbPosition(item);
		if (thumb > x - SCROLLBAR_SIZE - 1) 
		{
			thumb = x - SCROLLBAR_SIZE - 1;
		}
		dc_->drawHandlePic(thumb, y, SCROLLBAR_SIZE, SCROLLBAR_SIZE, dc_->assets_.scrollBarThumb);
		//
		listPtr->endPos = listPtr->startPos;
		size = item->window.rect.w - 2;
		// items
		// size contains max available space
		if (listPtr->elementStyle == LISTBOX_IMAGE) 
		{
			// fit = 0;
			x = item->window.rect.x + 1;
			y = item->window.rect.y + 1;
			for (i = listPtr->startPos; i < count; i++) 
			{
				// always draw at least one
				// which may overdraw the box if it is too small for the element
				image = dc_->feederItemImage(item->special, i);
				if (image) 
					dc_->drawHandlePic(x+1, y+1, listPtr->elementWidth - 2, listPtr->elementHeight - 2, image);

				if (i == item->cursorPos) 
					dc_->drawRect(x, y, listPtr->elementWidth-1, listPtr->elementHeight-1, item->window.borderSize, item->window.borderColor);

				size -= listPtr->elementWidth;
				if (size < listPtr->elementWidth) 
				{
					listPtr->drawPadding = size; //listPtr->elementWidth - size;
					break;
				}
				x += listPtr->elementWidth;
				listPtr->endPos++;
				// fit++;
			}
		} 
		//else 
		//{
		//	//
		//}
	} 
	else 
	{
		// draw scrollbar to right side of the window
		x = item->window.rect.x + item->window.rect.w - SCROLLBAR_SIZE - 1;
		y = item->window.rect.y + 1;
		dc_->drawHandlePic(x, y, SCROLLBAR_SIZE, SCROLLBAR_SIZE, dc_->assets_.scrollBarArrowUp);
		y += SCROLLBAR_SIZE - 1;

		listPtr->endPos = listPtr->startPos;
		size = item->window.rect.h - (SCROLLBAR_SIZE * 2);
		dc_->drawHandlePic(x, y, SCROLLBAR_SIZE, size+1, dc_->assets_.scrollBar);
		y += size - 1;
		dc_->drawHandlePic(x, y, SCROLLBAR_SIZE, SCROLLBAR_SIZE, dc_->assets_.scrollBarArrowDown);
		// thumb
		thumb = item_ListBox_ThumbDrawPosition(item);//Item_ListBox_ThumbPosition(item);
		if (thumb > y - SCROLLBAR_SIZE - 1) {
			thumb = y - SCROLLBAR_SIZE - 1;
		}
		dc_->drawHandlePic(x, thumb, SCROLLBAR_SIZE, SCROLLBAR_SIZE, dc_->assets_.scrollBarThumb);

		// adjust size for item painting
		size = item->window.rect.h - 2;
		if (listPtr->elementStyle == LISTBOX_IMAGE) 
		{
			// fit = 0;
			x = item->window.rect.x + 1;
			y = item->window.rect.y + 1;
			for (i = listPtr->startPos; i < count; i++) 
			{
				// always draw at least one
				// which may overdraw the box if it is too small for the element
				image = dc_->feederItemImage(item->special, i);
				if (image) 
				{
					dc_->drawHandlePic(x+1, y+1, listPtr->elementWidth - 2, listPtr->elementHeight - 2, image);
				}

				if (i == item->cursorPos) 
				{
					dc_->drawRect(x, y, listPtr->elementWidth - 1, listPtr->elementHeight - 1, item->window.borderSize, 
								item->window.borderColor);
				}

				listPtr->endPos++;
				size -= listPtr->elementWidth;
				if (size < listPtr->elementHeight) 
				{
					listPtr->drawPadding = listPtr->elementHeight - size;
					break;
				}
				y += listPtr->elementHeight;
				// fit++;
			}
		} 
		else 
		{
			x = item->window.rect.x + 1;
			y = item->window.rect.y + 1;
			for (i = listPtr->startPos; i < count; i++) 
			{
				const char *text;
				// always draw at least one
				// which may overdraw the box if it is too small for the element

				if (listPtr->numColumns > 0) 
				{
					int j;
					for (j = 0; j < listPtr->numColumns; j++) 
					{
						text = dc_->feederItemText(item->special, i, j, &optionalImage);
						if (optionalImage >= 0) 
						{
							dc_->drawHandlePic(x + 4 + listPtr->columnInfo[j].pos, y - 1 + listPtr->elementHeight / 2, 
								listPtr->columnInfo[j].width, listPtr->columnInfo[j].width, optionalImage);
						} 
						else if (text) 
						{
							dc_->drawText(x + 4 + listPtr->columnInfo[j].pos, y + listPtr->elementHeight, item->textscale, 
								item->window.foreColor, text, 0, listPtr->columnInfo[j].maxChars, item->textStyle);
						}
					}
				} 
				else 
				{
					text = dc_->feederItemText(item->special, i, 0, &optionalImage);
					if (optionalImage >= 0) 
					{
						//DC->drawHandlePic(x + 4 + listPtr->elementHeight, y, listPtr->columnInfo[j].width, listPtr->columnInfo[j].width, optionalImage);
					} 
					else if (text) 
					{
						dc_->drawText(x + 4, y + listPtr->elementHeight, item->textscale, item->window.foreColor, text,
									0, 0, item->textStyle);
					}
				}

				if (i == item->cursorPos) 
				{
					dc_->fillRect(x + 2, y + 2, item->window.rect.w - SCROLLBAR_SIZE - 4, listPtr->elementHeight, 
									item->window.outlineColor);
				}

				size -= listPtr->elementHeight;
				if (size < listPtr->elementHeight) 
				{
					listPtr->drawPadding = listPtr->elementHeight - size;
					break;
				}
				listPtr->endPos++;
				y += listPtr->elementHeight;
				// fit++;
			}
		}
	}
}

void 
UI_Utils::item_Model_Paint( itemDef_t *item ) 
{
	float x, y, w, h;
	refdef_t refdef;
	refEntity_t		ent;
	Vec3			mins, maxs, origin;
	Vec3			angles;
	modelDef_t *modelPtr = static_cast<modelDef_t*>(item->typeData);

	if (modelPtr == nullptr) 
		return;

	// setup the refdef
	refdef = {};
	refdef.rdflags = RDF_NOWORLDMODEL;
	AxisClear( refdef.viewaxis );
	x = item->window.rect.x+1;
	y = item->window.rect.y+1;
	w = item->window.rect.w-2;
	h = item->window.rect.h-2;

	adjustFrom640( &x, &y, &w, &h );

	refdef.x = x;
	refdef.y = y;
	refdef.width = w;
	refdef.height = h;

	dc_->modelBounds( item->asset, mins, maxs );

	origin[2] = -0.5 * ( mins[2] + maxs[2] );
	origin[1] = 0.5 * ( mins[1] + maxs[1] );

	// calculate distance so the model nearly fills the box
	//if (true) 
	//{
		float len = 0.5 * ( maxs[2] - mins[2] );		
		origin[0] = len / 0.268;	// len / tan( fov/2 )
		//origin[0] = len / tan(w/2);
	//} else {
	//	origin[0] = item->textscale;
	//}
	refdef.fov_x = (modelPtr->fov_x) ? modelPtr->fov_x : w;
	refdef.fov_y = (modelPtr->fov_y) ? modelPtr->fov_y : h;

	//refdef.fov_x = (int)((float)refdef.width / 640.0f * 90.0f);
	//xx = refdef.width / tan( refdef.fov_x / 360 * std::numbers::pi_v<float> );
	//refdef.fov_y = atan2( refdef.height, xx );
	//refdef.fov_y *= ( 360 / std::numbers::pi_v<float> );

	dc_->clearScene();

	refdef.time = dc_->realTime_;

	// add the model

	ent = {};

	//adjust = 5.0 * sin( (float)uis.realtime / 500 );
	//adjust = 360 % (int)((float)uis.realtime / 1000);
	//VectorSet( angles, 0, 0, 1 );

	// use item storage to track
	if (modelPtr->rotationSpeed) 
	{
		if (dc_->realTime_ > item->window.nextTime) 
		{
			item->window.nextTime = dc_->realTime_ + modelPtr->rotationSpeed;
			modelPtr->angle = (modelPtr->angle + 1) % 360;
		}
	}
	angles = Vec3( 0, modelPtr->angle, 0 );
	AnglesToAxis( angles, ent.axis );

	ent.hModel = item->asset;
	VectorCopy( origin, ent.origin );
	VectorCopy( origin, ent.lightingOrigin );
	ent.renderfx = RF_LIGHTING_ORIGIN | RF_NOSHADOW;
	VectorCopy( ent.origin, ent.oldorigin );

	dc_->addRefEntityToScene( &ent );
	dc_->renderScene( &refdef );

}

void 
UI_Utils::item_YesNo_Paint( itemDef_t *item ) 
{
	if( item->controlWidth > 0 )
	{
		item_Switch_Paint( item );
		return;
	}

	vec4_t newColor, lowLight;
	float value;
	menuDef_t *parent = static_cast<menuDef_t*>(item->parent);

	value = (item->cvar) ? dc_->getCVarValue(item->cvar) : 0;

	if (item->window.flags & WINDOW_HASFOCUS) 
	{
		lowLight[0] = 0.8 * parent->focusColor[0]; 
		lowLight[1] = 0.8 * parent->focusColor[1]; 
		lowLight[2] = 0.8 * parent->focusColor[2]; 
		lowLight[3] = 0.8 * parent->focusColor[3]; 
		lerpColor(parent->focusColor,lowLight,newColor,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
	} 
	else 
	{
		memcpy(&newColor, &item->window.foreColor, sizeof(vec4_t));
	}

	if (item->text) 
	{
		item_Text_Paint(item);
		dc_->drawText(item->textRect.x + item->textRect.w + 8, item->textRect.y, item->textscale, newColor, 
				(value != 0) ? "Yes" : "No", 0, 0, item->textStyle);
	} 
	else 
	{
		dc_->drawText(item->textRect.x, item->textRect.y, item->textscale, newColor, (value != 0) ? "Yes" : "No", 0, 0, 
			item->textStyle);
	}
}


// keep the current value in the list even if it is not offered, its monitor may be switched off
void
UI_Utils::item_Multi_ReadList( itemDef_t *item )
{
	multiDef_t *multiPtr = static_cast<multiDef_t*>( item->typeData );
	if( !multiPtr || !multiPtr->listCvar )
		return;

	char value[MAX_QPATH];
	dc_->getCVarString( item->cvar, value, sizeof( value ) );
	dc_->getCVarString( multiPtr->listCvar, multiPtr->listed, MAX_MULTI_LIST );
	const int length = static_cast<int>( strlen( multiPtr->listed ) );

	bool found = false;
	multiPtr->count = 0;
	for( char *name = multiPtr->listed; *name && multiPtr->count < MAX_MULTI_CVARS - 1; )
	{
		char *text = strchr( name, '\\' );
		if( !text )
			break;
		*text++ = 0;
		char *next = strchr( text, '\\' );
		if( next )
			*next++ = 0;
		multiPtr->cvarList[multiPtr->count] = name;
		multiPtr->cvarStr[multiPtr->count++] = text;
		found |= !Q_stricmp( text, value );
		if( !next )
			break;
		name = next;
	}

	if( found )
		return;
	char *own = multiPtr->listed + length + 1;
	const int room = MAX_MULTI_LIST - length - 1;
	const int valueSize = static_cast<int>( strlen( value ) ) + 1;
	if( room <= valueSize )
		return;
	Q_strncpyz( own, value, room );
	Com_sprintf( own + valueSize, room - valueSize, "%s (not connected)", value );
	multiPtr->cvarStr[multiPtr->count] = own;
	multiPtr->cvarList[multiPtr->count++] = own + valueSize;
}

void 
UI_Utils::item_Multi_Paint( itemDef_t *item ) 
{
	item_Multi_ReadList( item );

	if( item->controlWidth > 0 )
	{
		if( item->controlKind == CONTROL_SEGMENTED )
			item_Segmented_Paint( item );
		else if( item->controlKind == CONTROL_DROPDOWN )
			item_Dropdown_Paint( item );
		else
			item_Stepper_Paint( item );
		return;
	}

	vec4_t newColor, lowLight;
	const char *text = "";
	menuDef_t *parent = static_cast<menuDef_t*>(item->parent);

	if (item->window.flags & WINDOW_HASFOCUS) 
	{
		lowLight[0] = 0.8 * parent->focusColor[0]; 
		lowLight[1] = 0.8 * parent->focusColor[1]; 
		lowLight[2] = 0.8 * parent->focusColor[2]; 
		lowLight[3] = 0.8 * parent->focusColor[3]; 
		lerpColor(parent->focusColor,lowLight,newColor,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
	} 
	else 
	{
		memcpy(&newColor, &item->window.foreColor, sizeof(vec4_t));
	}

	text = item_Multi_Setting(item);

	if (item->text) 
	{
		item_Text_Paint(item);
		dc_->drawText(item->textRect.x + item->textRect.w + 8, item->textRect.y, item->textscale, newColor, 
			text, 0, 0, item->textStyle);
	} 
	else 
	{
		dc_->drawText(item->textRect.x, item->textRect.y, item->textscale, newColor, text, 0, 0, item->textStyle);
	}
}

void 
UI_Utils::item_Bind_Paint( itemDef_t *item ) 
{
	vec4_t newColor, lowLight;
	float value;
	int maxChars = 0;
	menuDef_t *parent = static_cast<menuDef_t*>(item->parent);
	editFieldDef_t *editPtr = static_cast<editFieldDef_t*>(item->typeData);
	if (item->controlWidth > 0) 
	{
		item_BindRow_Paint(item);
		return;
	}
	if (editPtr) 
		maxChars = editPtr->maxPaintChars;

	value = (item->cvar) ? dc_->getCVarValue(item->cvar) : 0;

	if (item->window.flags & WINDOW_HASFOCUS) 
	{
		if (bindItem_ == item) 
		{
			lowLight[0] = 0.8f * 1.0f;
			lowLight[1] = 0.8f * 0.0f;
			lowLight[2] = 0.8f * 0.0f;
			lowLight[3] = 0.8f * 1.0f;
		} 
		else 
		{
			lowLight[0] = 0.8f * parent->focusColor[0]; 
			lowLight[1] = 0.8f * parent->focusColor[1]; 
			lowLight[2] = 0.8f * parent->focusColor[2]; 
			lowLight[3] = 0.8f * parent->focusColor[3]; 
		}
		lerpColor(parent->focusColor,lowLight,newColor,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
	} 
	else 
	{
		memcpy(&newColor, &item->window.foreColor, sizeof(vec4_t));
	}

	if (item->text) 
	{
		// a key kept down while assigning becomes this command's long press
		const bool assigning = waitingForKey_ && bindItem_ == item;
		if (assigning && pendingBindKey_ != -1 && dc_->realTime_ - pendingBindTime_ >= ControlUtils::holdTime) 
			item_Bind_Assign(item, pendingBindKey_, true);

		item_Text_Paint(item);
		controlUtils_->bindingFromName(item->cvar);
		dc_->drawText(item->textRect.x + item->textRect.w + 8, item->textRect.y, item->textscale, newColor,
					assigning && waitingForKey_ ? "tap a key, or hold it for long press" : controlUtils_->nameBind1_, 0, maxChars, item->textStyle);
	} 
	else 
	{
		dc_->drawText(item->textRect.x, item->textRect.y, item->textscale, newColor, (value != 0) ? "FIXME" : "FIXME", 
			0, maxChars, item->textStyle);
	}
}

void 
UI_Utils::item_Slider_Paint(itemDef_t *item) 
{
	if( item->controlWidth > 0 )
	{
		item_SliderBar_Paint( item );
		return;
	}

	vec4_t newColor, lowLight;
	float x, y, value;
	menuDef_t *parent = static_cast<menuDef_t*>(item->parent);

	value = (item->cvar) ? dc_->getCVarValue(item->cvar) : 0;

	if (item->window.flags & WINDOW_HASFOCUS) 
	{
		lowLight[0] = 0.8 * parent->focusColor[0]; 
		lowLight[1] = 0.8 * parent->focusColor[1]; 
		lowLight[2] = 0.8 * parent->focusColor[2]; 
		lowLight[3] = 0.8 * parent->focusColor[3]; 
		lerpColor(parent->focusColor,lowLight,newColor,0.5f+0.5f*sinf(dc_->realTime_ / PULSE_DIVISOR));
	} 
	else 
	{
		memcpy(&newColor, &item->window.foreColor, sizeof(vec4_t));
	}

	y = item->window.rect.y;
	if (item->text)
	{
		item_Text_Paint(item);
		x = item->textRect.x + item->textRect.w + 8;
	} 
	else 
	{
		x = item->window.rect.x;
	}
	dc_->setColor(newColor);
	dc_->drawHandlePic( x, y, SLIDER_WIDTH, SLIDER_HEIGHT, dc_->assets_.sliderBar );

	x = item_Slider_ThumbPosition(item);
	dc_->drawHandlePic( x - (SLIDER_THUMB_WIDTH / 2), y - 2, SLIDER_THUMB_WIDTH, SLIDER_THUMB_HEIGHT, 
		dc_->assets_.sliderThumb );

}

void 
UI_Utils::item_Text_Wrapped_Paint( itemDef_t *item ) 
{
	char text[1024];
	const char *p, *start, *textPtr;
	char buff[1024];
	int length;
	int width, height;
	float x, y;
	vec4_t color;

	// now paint the text and/or any optional images
	// default to left

	if (item->text == nullptr) 
	{
		if (item->cvar == nullptr) 
			return;
		else 
		{
			dc_->getCVarString(item->cvar, text, sizeof(text));
			textPtr = text;
		}
	}
	else 
	{
		textPtr = item->text;
	}
	if (*textPtr == '\0') {
		return;
	}

	item_TextColor(item, &color);
	item_SetTextExtents(item, &width, &height, textPtr);

	x = item->textRect.x;
	y = item->textRect.y;
	start = textPtr;
	p = strchr(textPtr, '\r');
	while (p && *p) 
	{
		length = p-start+1;
		if (length > sizeof(buff)) {
			length = sizeof(buff);
		}
		Q_strncpyz(buff, start, length);
		dc_->drawText(x, y, item->textscale, color, buff, 0, 0, item->textStyle);
		y += height + 5;
		start += length;
		p = strchr(p+1, '\r');
	}
	dc_->drawText(x, y, item->textscale, color, start, 0, 0, item->textStyle);
}

void 
UI_Utils::item_SetTextExtents( itemDef_t *item, int *width, int *height, const char *text ) 
{
	const char *textPtr = (text) ? text : item->text;

	if (textPtr == nullptr ) 
		return;

	dc_->boldText_ = ( item->window.flags & WINDOW_BOLD ) != 0;
	*width = item->textRect.w;
	*height = item->textRect.h;

	// keeps us from computing the widths and heights more than once
	if (*width == 0 || (item->cvar && textPtr != item->text) || (item->type == ITEM_TYPE_OWNERDRAW && item->textalignment == ITEM_ALIGN_CENTER)) 
	{
		int originalWidth = dc_->textWidth(textPtr, item->textscale, 0);

		if (item->type == ITEM_TYPE_OWNERDRAW && (item->textalignment == ITEM_ALIGN_CENTER || 
			item->textalignment == ITEM_ALIGN_RIGHT)) 
		{
			originalWidth += dc_->ownerDrawWidth(item->window.ownerDraw, item->textscale);
		}
		else if (item->type == ITEM_TYPE_EDITFIELD && item->textalignment == ITEM_ALIGN_CENTER && item->cvar) 
		{
			char buff[256];
			dc_->getCVarString(item->cvar, buff, 256);
			originalWidth += dc_->textWidth(buff, item->textscale, 0);
		}

		*width = dc_->textWidth(textPtr, item->textscale, 0);
		*height = dc_->textHeight(textPtr, item->textscale, 0);
		item->textRect.w = *width;
		item->textRect.h = *height;
		item->textRect.x = item->textalignx;
		item->textRect.y = item->textaligny;
		if (item->centreText) 
		{
			item->textRect.x = ( item->window.rect.w - *width ) * 0.5f;
			item->textRect.y = ( item->window.rect.h + *height ) * 0.5f;
		}
		if (item->textalignment == ITEM_ALIGN_RIGHT) 
		{
			item->textRect.x = item->textalignx - originalWidth;
		} 
		else if (item->textalignment == ITEM_ALIGN_CENTER) 
		{
			item->textRect.x = item->textalignx - originalWidth / 2;
		}

		toWindowCoords(&item->textRect.x, &item->textRect.y, &item->window);
	}
}


int
UI_Utils::item_ListBox_ThumbDrawPosition( itemDef_t *item ) 
{
	int min, max;

	if (itemCapture_ == item) 
	{
		if (item->window.flags & WINDOW_HORIZONTAL) 
		{
			min = item->window.rect.x + SCROLLBAR_SIZE + 1;
			max = item->window.rect.x + item->window.rect.w - 2*SCROLLBAR_SIZE - 1;
			if (dc_->cursorX_ >= min + SCROLLBAR_SIZE/2 && dc_->cursorX_ <= max + SCROLLBAR_SIZE/2) 
			{
				return dc_->cursorX_ - SCROLLBAR_SIZE/2;
			}
			else 
			{
				return item_ListBox_ThumbPosition(item);
			}
		}
		else {
			min = item->window.rect.y + SCROLLBAR_SIZE + 1;
			max = item->window.rect.y + item->window.rect.h - 2*SCROLLBAR_SIZE - 1;
			if (dc_->cursorY_ >= min + SCROLLBAR_SIZE/2 && dc_->cursorY_ <= max + SCROLLBAR_SIZE/2) 
			{
				return dc_->cursorY_ - SCROLLBAR_SIZE/2;
			}
			else 
			{
				return item_ListBox_ThumbPosition(item);
			}
		}
	}
	else 
	{
		return item_ListBox_ThumbPosition(item);
	}
}


int 
UI_Utils::item_ListBox_ThumbPosition( itemDef_t *item ) 
{
	float max, pos, size;
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>(item->typeData);

	max = item_ListBox_MaxScroll(item);
	if (item->window.flags & WINDOW_HORIZONTAL) {
		size = item->window.rect.w - (SCROLLBAR_SIZE * 2) - 2;
		if (max > 0) {
			pos = (size-SCROLLBAR_SIZE) / max;
		} else {
			pos = 0;
		}
		pos *= listPtr->startPos;
		return item->window.rect.x + 1 + SCROLLBAR_SIZE + pos;
	}
	else {
		size = item->window.rect.h - (SCROLLBAR_SIZE * 2) - 2;
		if (max > 0) {
			pos = (size-SCROLLBAR_SIZE) / max;
		} else {
			pos = 0;
		}
		pos *= listPtr->startPos;
		return item->window.rect.y + 1 + SCROLLBAR_SIZE + pos;
	}
}

const char* 
UI_Utils::item_Multi_Setting( itemDef_t *item ) 
{
	char buff[1024];
	float value = 0;
	int i;
	multiDef_t *multiPtr = static_cast<multiDef_t*>(item->typeData);
	if (multiPtr) 
	{
		if (multiPtr->strDef) 
		{
			dc_->getCVarString(item->cvar, buff, sizeof(buff));
		} 
		else 
		{
			value = dc_->getCVarValue(item->cvar);
		}
		for (i = 0; i < multiPtr->count; i++) 
		{
			if (multiPtr->strDef) 
			{
				if (Q_stricmp(buff, multiPtr->cvarStr[i]) == 0) 
				{
					return multiPtr->cvarList[i];
				}
			} 
			else 
			{
 				if (multiPtr->cvarValue[i] == value) 
				{
					return multiPtr->cvarList[i];
 				}
 			}
 		}
	}
	static char byHand[MAX_CVAR_VALUE_STRING];
	if( multiPtr && item->cvar )
	{
		dc_->getCVarString( item->cvar, byHand, sizeof(byHand) );
		return byHand;
	}
	return "";
}


float 
UI_Utils::item_Slider_ThumbPosition( itemDef_t *item ) 
{
	float value, range, x, width;
	editFieldDef_t *editDef = reinterpret_cast<editFieldDef_t*>(item->typeData);

	item_Slider_Track( item, &x, &width );

	if (!editDef || !item->cvar) 
		return x;

	value = dc_->getCVarValue(item->cvar);

	if (value < editDef->minVal) 
		value = editDef->minVal;
	else if (value > editDef->maxVal) 
		value = editDef->maxVal;

	range = editDef->maxVal - editDef->minVal;
	value -= editDef->minVal;
	value /= range;
	//value /= (editDef->maxVal - editDef->minVal);
	value *= width;
	x += value;
	// vm fuckage
	//x = x + (((float)value / editDef->maxVal) * SLIDER_WIDTH);
	return x;
}


int 
UI_Utils::item_ListBox_MaxScroll( itemDef_t *item ) 
{
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>(item->typeData);
	int count = dc_->feederCount(item->special);
	int max;

	if (item->window.flags & WINDOW_HORIZONTAL) 
	{
		max = count - (item->window.rect.w / listPtr->elementWidth) + 1;
	}
	else 
	{
		max = count - (item->window.rect.h / listPtr->elementHeight) + 1;
	}
	if (max < 0) 
	{
		return 0;
	}
	return max;
}

void 
UI_Utils::item_CacheContents( itemDef_t *item ) 
{
	if (item) 
	{
		window_CacheContents(&item->window);
	}

}


void 
UI_Utils::item_MouseEnter( itemDef_t *item, float x, float y ) 
{
	rectDef_t r;
	if (item) 
	{
		r = item->textRect;
		r.y -= r.h;
		// in the text rect?

		// items can be enabled and disabled based on cvars
		if (item->cvarFlags & (CVAR_ENABLE | CVAR_DISABLE) && !item_EnableShowViaCvar(item, CVAR_ENABLE))
			return;

		if (item->cvarFlags & (CVAR_SHOW | CVAR_HIDE) && !item_EnableShowViaCvar(item, CVAR_SHOW))
			return;

		if (rect_ContainsPoint(&r, x, y)) 
		{
			if (!(item->window.flags & WINDOW_MOUSEOVERTEXT)) 
			{
				item_RunScript(item, item->mouseEnterText);
				item->window.flags |= WINDOW_MOUSEOVERTEXT;
			}
			if (!(item->window.flags & WINDOW_MOUSEOVER)) 
			{
				item_RunScript(item, item->mouseEnter);
				item->window.flags |= WINDOW_MOUSEOVER;
			}

		} 
		else 
		{
			// not in the text rect
			if (item->window.flags & WINDOW_MOUSEOVERTEXT) 
			{
				// if we were
				item_RunScript(item, item->mouseExitText);
				item->window.flags &= ~WINDOW_MOUSEOVERTEXT;
			}
			if (!(item->window.flags & WINDOW_MOUSEOVER)) 
			{
				item_RunScript(item, item->mouseEnter);
				item->window.flags |= WINDOW_MOUSEOVER;
			}

			if (item->type == ITEM_TYPE_LISTBOX) 
			{
				item_ListBox_MouseEnter(item, x, y);
			}
		}
	}
}

void 
UI_Utils::item_MouseLeave( itemDef_t *item ) 
{
	if (item) 
	{
		if (item->window.flags & WINDOW_MOUSEOVERTEXT) 
		{
			item_RunScript(item, item->mouseExitText);
			item->window.flags &= ~WINDOW_MOUSEOVERTEXT;
		}
		item_RunScript(item, item->mouseExit);
		item->window.flags &= ~(WINDOW_LB_RIGHTARROW | WINDOW_LB_LEFTARROW);
	}
}


void 
UI_Utils::item_ListBox_MouseEnter(itemDef_t *item, float x, float y) 
{
	rectDef_t r;
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>(item->typeData);
        
	item->window.flags &= ~(WINDOW_LB_LEFTARROW | WINDOW_LB_RIGHTARROW | WINDOW_LB_THUMB | WINDOW_LB_PGUP | WINDOW_LB_PGDN);
	item->window.flags |= item_ListBox_OverLB(item, x, y);
	if( listPtr->flat )
		return;

	if (item->window.flags & WINDOW_HORIZONTAL) 
	{
		if (!(item->window.flags & (WINDOW_LB_LEFTARROW | WINDOW_LB_RIGHTARROW | WINDOW_LB_THUMB | WINDOW_LB_PGUP | WINDOW_LB_PGDN))) 
		{
			// check for selection hit as we have exausted buttons and thumb
			if (listPtr->elementStyle == LISTBOX_IMAGE) 
			{
				r.x = item->window.rect.x;
				r.y = item->window.rect.y;
				r.h = item->window.rect.h - SCROLLBAR_SIZE;
				r.w = item->window.rect.w - listPtr->drawPadding;
				if (rect_ContainsPoint(&r, x, y)) 
				{
					listPtr->cursorPos =  static_cast<int>((x - r.x) / listPtr->elementWidth)  + listPtr->startPos;
					if (listPtr->cursorPos >= listPtr->endPos) 
						listPtr->cursorPos = listPtr->endPos;
				}
			} 
			else 
			{
				// text hit.. 
			}
		}
	} 
	else if (!(item->window.flags & (WINDOW_LB_LEFTARROW | WINDOW_LB_RIGHTARROW | WINDOW_LB_THUMB | WINDOW_LB_PGUP | WINDOW_LB_PGDN))) 
	{
		r.x = item->window.rect.x;
		r.y = item->window.rect.y;
		r.w = item->window.rect.w - SCROLLBAR_SIZE;
		r.h = item->window.rect.h - listPtr->drawPadding;
		if (rect_ContainsPoint(&r, x, y)) 
		{
			listPtr->cursorPos =  static_cast<int>((y - 2 - r.y) / listPtr->elementHeight)  + listPtr->startPos;
			if (listPtr->cursorPos > listPtr->endPos) 
				listPtr->cursorPos = listPtr->endPos;
		}
	}
}

int 
UI_Utils::item_ListBox_OverLB( itemDef_t *item, float x, float y ) 
{
	rectDef_t r;
	listBoxDef_t *listPtr;
	int thumbstart;
	int count;

	count = dc_->feederCount(item->special);
	listPtr = static_cast<listBoxDef_t*>(item->typeData);
	if( listPtr->flat )
		return item_FlatList_OverBar( item, x, y );
	if (item->window.flags & WINDOW_HORIZONTAL) 
	{
		// check if on left arrow
		r.x = item->window.rect.x;
		r.y = item->window.rect.y + item->window.rect.h - SCROLLBAR_SIZE;
		r.h = r.w = SCROLLBAR_SIZE;
		if (rect_ContainsPoint(&r, x, y)) 
			return WINDOW_LB_LEFTARROW;

		// check if on right arrow
		r.x = item->window.rect.x + item->window.rect.w - SCROLLBAR_SIZE;
		if (rect_ContainsPoint(&r, x, y)) 
			return WINDOW_LB_RIGHTARROW;

		// check if on thumb
		thumbstart = item_ListBox_ThumbPosition(item);
		r.x = thumbstart;
		if (rect_ContainsPoint(&r, x, y))
			return WINDOW_LB_THUMB;

		r.x = item->window.rect.x + SCROLLBAR_SIZE;
		r.w = thumbstart - r.x;
		if (rect_ContainsPoint(&r, x, y))
			return WINDOW_LB_PGUP;

		r.x = thumbstart + SCROLLBAR_SIZE;
		r.w = item->window.rect.x + item->window.rect.w - SCROLLBAR_SIZE;
		if (rect_ContainsPoint(&r, x, y)) 
			return WINDOW_LB_PGDN;

	} 
	else 
	{
		r.x = item->window.rect.x + item->window.rect.w - SCROLLBAR_SIZE;
		r.y = item->window.rect.y;
		r.h = r.w = SCROLLBAR_SIZE;
		if (rect_ContainsPoint(&r, x, y)) 
			return WINDOW_LB_LEFTARROW;

		r.y = item->window.rect.y + item->window.rect.h - SCROLLBAR_SIZE;
		if (rect_ContainsPoint(&r, x, y)) 
			return WINDOW_LB_RIGHTARROW;

		thumbstart = item_ListBox_ThumbPosition(item);
		r.y = thumbstart;
		if (rect_ContainsPoint(&r, x, y)) 
			return WINDOW_LB_THUMB;

		r.y = item->window.rect.y + SCROLLBAR_SIZE;
		r.h = thumbstart - r.y;
		if (rect_ContainsPoint(&r, x, y)) 
			return WINDOW_LB_PGUP;

		r.y = thumbstart + SCROLLBAR_SIZE;
		r.h = item->window.rect.y + item->window.rect.h - SCROLLBAR_SIZE;
		if (rect_ContainsPoint(&r, x, y))
			return WINDOW_LB_PGDN;
	}
	return 0;
}

void 
UI_Utils::item_SetMouseOver( itemDef_t *item, bool focus ) 
{
	if (item) 
	{
		if (focus) 
			item->window.flags |= WINDOW_MOUSEOVER;
		else	
			item->window.flags &= ~WINDOW_MOUSEOVER;
	}
}

bool
UI_Utils::item_Bind_HandleKey( itemDef_t *item, int key, int down ) 
{
	int			id;

	if (!waitingForKey_)
	{
		const bool clicked = key == K_MOUSE1 && rect_ContainsPoint(&item->window.rect, dc_->cursorX_, dc_->cursorY_);
		if (!down || !(clicked || key == K_ENTER)) 
			return false;

		waitingForKey_ = true;
		bindItem_ = item;
		pendingBindKey_ = -1;
		return true;
	}

	if (bindItem_ == nullptr) 
		return true;

	if (key & K_CHAR_FLAG) 
		return true;

	if (!down)
	{
		// let go before the hold time: an ordinary key for this command
		if (key == pendingBindKey_) 
			item_Bind_Assign(item, key, false);
		return true;
	}

	switch (key)
	{
		case K_ESCAPE:
			waitingForKey_ = false;
			pendingBindKey_ = -1;
			return true;

		case K_BACKSPACE:
			id = controlUtils_->bindingIDFromName(item->cvar);
			if (id != -1) 
			{
				controlUtils_->bindings_[id].bind1_ = -1;
				controlUtils_->bindings_[id].bind2_ = -1;
				controlUtils_->bindings_[id].hold_ = -1;
			}
			controlUtils_->setConfig(true);
			waitingForKey_ = false;
			bindItem_ = nullptr;
			return true;

		case '`':
			return true;
	}

	if (pendingBindKey_ == -1)
	{
		pendingBindKey_ = key;
		pendingBindTime_ = dc_->realTime_;
	}
	return true;
}

void
UI_Utils::item_Bind_Assign( itemDef_t *item, int key, bool hold ) 
{
	int			id;
	int			i;

	pendingBindKey_ = -1;

	if (hold)
	{
		// the key keeps its tap command and gains this one for a long press
		id = controlUtils_->bindingIDFromName(item->cvar);
		if (id != -1)
		{
			for (ControlUtils::Binding& other : controlUtils_->bindings_)
			{
				if (other.hold_ == key) 
					other.hold_ = -1;
			}
			ControlUtils::Binding& binding = controlUtils_->bindings_[id];
			if (binding.bind1_ == key)
			{
				binding.bind1_ = binding.bind2_;
				binding.bind2_ = -1;
			}
			else if (binding.bind2_ == key) 
				binding.bind2_ = -1;
			binding.hold_ = key;
		}
		controlUtils_->setConfig(true);
		waitingForKey_ = false;
		return;
	}

	if (key != -1)
	{
		size_t bindCount = controlUtils_->bindings_.size();
		for (i=0; i < bindCount; i++)
		{

			if (controlUtils_->bindings_[i].bind2_ == key) 
				controlUtils_->bindings_[i].bind2_ = -1;

			if (controlUtils_->bindings_[i].bind1_ == key)
			{
				controlUtils_->bindings_[i].bind1_ = controlUtils_->bindings_[i].bind2_;
				controlUtils_->bindings_[i].bind2_ = -1;
			}
		}
	}


	id = controlUtils_->bindingIDFromName(item->cvar);

	if (id != -1) 
	{
		if (controlUtils_->bindings_[id].hold_ == key) 
			controlUtils_->bindings_[id].hold_ = -1;

		if (key == -1) 
		{
			if( controlUtils_->bindings_[id].bind1_ != -1 ) 
			{
				dc_->setBinding( controlUtils_->bindings_[id].bind1_, "" );
				controlUtils_->bindings_[id].bind1_ = -1;
			}
			if( controlUtils_->bindings_[id].bind2_ != -1 ) 
			{
				dc_->setBinding( controlUtils_->bindings_[id].bind2_, "" );
				controlUtils_->bindings_[id].bind2_ = -1;
			}
		}
		else if (controlUtils_->bindings_[id].bind1_ == -1) 
		{
			controlUtils_->bindings_[id].bind1_ = key;
		}
		else if (controlUtils_->bindings_[id].bind1_ != key && controlUtils_->bindings_[id].bind2_ == -1) 
		{
			controlUtils_->bindings_[id].bind2_ = key;
		}
		else 
		{
			dc_->setBinding( controlUtils_->bindings_[id].bind1_, "" );
			dc_->setBinding( controlUtils_->bindings_[id].bind2_, "" );
			controlUtils_->bindings_[id].bind1_ = key;
			controlUtils_->bindings_[id].bind2_ = -1;
		}						
	}

	controlUtils_->setConfig(true);	
	waitingForKey_ = false;
}

bool 
UI_Utils::item_TextField_HandleKey( itemDef_t *item, int key ) 
{
	char buff[1024];
	int len;
	itemDef_t *newItem = nullptr;
	editFieldDef_t *editPtr = static_cast<editFieldDef_t*>(item->typeData);

	if (item->cvar) 
	{
		memset(buff, 0, sizeof(buff));
		dc_->getCVarString(item->cvar, buff, sizeof(buff));
		len = strlen(buff);
		if (editPtr->maxChars && len > editPtr->maxChars) 
			len = editPtr->maxChars;
		if ( key & K_CHAR_FLAG ) 
		{
			key &= ~K_CHAR_FLAG;


			if (key == 'h' - 'a' + 1 )	
			{	// ctrl-h is backspace
				if ( item->cursorPos > 0 ) 
				{
					memmove( &buff[item->cursorPos - 1], &buff[item->cursorPos], len + 1 - item->cursorPos);
					item->cursorPos--;
					if (item->cursorPos < editPtr->paintOffset)
						editPtr->paintOffset--;
				}
				dc_->setCVar(item->cvar, buff);
	    		return true;
			}


			//
			// ignore any non printable chars
			//
			if ( key < 32 || !item->cvar) 
			    return true;

			if (item->type == ITEM_TYPE_NUMERICFIELD) 
			{
				if (key < '0' || key > '9') 
					return false;
			}

			if (!dc_->getOverstrikeMode()) 
			{
				if (( len == MAX_EDITFIELD - 1 ) || (editPtr->maxChars && len >= editPtr->maxChars)) 
					return true;
				memmove( &buff[item->cursorPos + 1], &buff[item->cursorPos], len + 1 - item->cursorPos );
			} 
			else 
			{
				if (editPtr->maxChars && item->cursorPos >= editPtr->maxChars) 
					return true;
			}

			buff[item->cursorPos] = key;

			dc_->setCVar(item->cvar, buff);

			if (item->cursorPos < len + 1) 
			{
				item->cursorPos++;
				if (editPtr->maxPaintChars && item->cursorPos > editPtr->maxPaintChars) 
					editPtr->paintOffset++;
			}

		} 
		else 
		{

			if ( key == K_DEL || key == K_KP_DEL ) 
			{
				if ( item->cursorPos < len ) 
				{
					memmove( buff + item->cursorPos, buff + item->cursorPos + 1, len - item->cursorPos);
					dc_->setCVar(item->cvar, buff);
				}
				return true;
			}

			if ( key == K_RIGHTARROW || key == K_KP_RIGHTARROW ) 
			{
				if (editPtr->maxPaintChars && item->cursorPos >= editPtr->maxPaintChars && item->cursorPos < len) {
					item->cursorPos++;
					editPtr->paintOffset++;
					return true;
				}
				if (item->cursorPos < len) 
					item->cursorPos++;
				return true;
			}

			if ( key == K_LEFTARROW || key == K_KP_LEFTARROW ) 
			{
				if ( item->cursorPos > 0 ) 
					item->cursorPos--;
				if (item->cursorPos < editPtr->paintOffset) 
					editPtr->paintOffset--;
				return true;
			}

			if ( key == K_HOME || key == K_KP_HOME) 
			{	
				// || ( tolower(key) == 'a' && Keys::isDown( K_CTRL ) ) ) {
				item->cursorPos = 0;
				editPtr->paintOffset = 0;
				return true;
			}

			if ( key == K_END || key == K_KP_END)  
			{
				// ( tolower(key) == 'e' && Keys::isDown( K_CTRL ) ) ) {
				item->cursorPos = len;
				if(item->cursorPos > editPtr->maxPaintChars) 
					editPtr->paintOffset = len - editPtr->maxPaintChars;
				return true;
			}

			if ( key == K_INS || key == K_KP_INS ) 
			{
				dc_->setOverstrikeMode(!dc_->getOverstrikeMode());
				return true;
			}
		}

		if (key == K_TAB || key == K_DOWNARROW || key == K_KP_DOWNARROW) 
		{
			newItem = menu_SetNextCursorItem(reinterpret_cast<menuDef_t*>(item->parent));
			if (newItem && (newItem->type == ITEM_TYPE_EDITFIELD || newItem->type == ITEM_TYPE_NUMERICFIELD)) 
				editItem_ = newItem;
		}

		if (key == K_UPARROW || key == K_KP_UPARROW) 
		{
			newItem = menu_SetPrevCursorItem(reinterpret_cast<menuDef_t*>(item->parent));
			if (newItem && (newItem->type == ITEM_TYPE_EDITFIELD || newItem->type == ITEM_TYPE_NUMERICFIELD)) 
				editItem_ = newItem;
		}

		if ( key == K_ENTER || key == K_KP_ENTER || key == K_ESCAPE)  
			return false;

		return true;
	}
	return false;

}

void 
UI_Utils::item_Action( itemDef_t *item ) 
{
	if (item) 
	{
		if (item->tabCvar) 
			dc_->setCVar(item->tabCvar, item->tabValue);
		item_RunScript(item, item->action);
		if (item->opens)
			item_OpenInPlace(item);
	}
}

void 
UI_Utils::item_OpenInPlace( itemDef_t *item ) 
{
	menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	if( item_OpensOwnMenu( item ) )
	{
		item_RunScript( item, menu->onESC );
		return;
	}
	menu_CloseByName( menu->window.name );
	if( menuDef_t *opened = menu_ActivateByName( item->opens ) )
		opened->openTime = dc_->realTime_ - opened->fadeInTime;		// no fade, both menus look alike
}


bool 
UI_Utils::item_HandleKey( itemDef_t *item, int key, int down ) 
{
	if (itemCapture_) 
	{
		item_StopCapture(itemCapture_);
		itemCapture_ = nullptr;
		captureTool_.reset();
	} 
	else 
	{
	  // bk001206 - parentheses
		if ( down && ( key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3 ) ) 
			item_StartCapture(item, key);
	}

	if (!down)
		return false;

  switch (item->type)
  {
  case ITEM_TYPE_BUTTON:
      return false;
      break;
  case ITEM_TYPE_RADIOBUTTON:
      return false;
      break;
  case ITEM_TYPE_CHECKBOX:
      return false;
      break;
  case ITEM_TYPE_EDITFIELD:
  case ITEM_TYPE_NUMERICFIELD:
      //return Item_TextField_HandleKey(item, key);
      return false;
      break;
  case ITEM_TYPE_COMBO:
      return false;
      break;
  case ITEM_TYPE_LISTBOX:
      return item_ListBox_HandleKey(item, key, down, false);
      break;
  case ITEM_TYPE_YESNO:
      return item_YesNo_HandleKey(item, key);
      break;
  case ITEM_TYPE_MULTI:
      return item_Multi_HandleKey(item, key);
      break;
  case ITEM_TYPE_OWNERDRAW:
      return item_OwnerDraw_HandleKey(item, key);
      break;
  case ITEM_TYPE_BIND:
	return item_Bind_HandleKey(item, key, down);
      break;
  case ITEM_TYPE_SLIDER:
      return item_Slider_HandleKey(item, key, down);
      break;
  //case ITEM_TYPE_IMAGE:
    //  Item_Image_Paint(item);
    //  break;
  default:
      return false;
      break;
	}
	//return false;
}

void 
UI_Utils::item_StartCapture( itemDef_t *item, int key ) 
{
	int flags;
	switch (item->type) 
	{
    case ITEM_TYPE_EDITFIELD:
    case ITEM_TYPE_NUMERICFIELD:

		case ITEM_TYPE_LISTBOX:
		{
			flags = item_ListBox_OverLB(item, dc_->cursorX_, dc_->cursorY_);
			if (flags & (WINDOW_LB_LEFTARROW | WINDOW_LB_RIGHTARROW)) 
			{
				scrollInfo_.nextScrollTime_ = dc_->realTime_ + SCROLL_TIME_START;
				scrollInfo_.nextAdjustTime_ = dc_->realTime_ + SCROLL_TIME_ADJUST;
				scrollInfo_.adjustValue_ = SCROLL_TIME_START;
				scrollInfo_.scrollKey_ = key;
				scrollInfo_.scrollDir_ = (flags & WINDOW_LB_LEFTARROW) ? true : false;
				scrollInfo_.item_ = item;
				captureTool_ = std::make_unique<UI_Capture_ListBoxAuto>( &scrollInfo_ );
				itemCapture_ = item;
			} 
			else if (flags & WINDOW_LB_THUMB) 
			{
				scrollInfo_.scrollKey_ = key;
				scrollInfo_.item_ = item;
				scrollInfo_.xStart_ = dc_->cursorX_;
				scrollInfo_.yStart_ = dc_->cursorY_;
				captureTool_ = std::make_unique<UI_Capture_ListBoxThumb>( &scrollInfo_ );
				itemCapture_ = item;
			}
			break;
		}
		case ITEM_TYPE_SLIDER:
		{
			if (item->controlKind == CONTROL_COUNTER) 
				break;
			flags = item_Slider_OverSlider(item, dc_->cursorX_, dc_->cursorY_);
			if (flags & WINDOW_LB_THUMB) 
			{
				scrollInfo_.scrollKey_ = key;
				scrollInfo_.item_ = item;
				scrollInfo_.xStart_ = dc_->cursorX_;
				scrollInfo_.yStart_ = dc_->cursorY_;
				captureTool_ = std::make_unique<UI_Capture_SliderThumb>( &scrollInfo_ );
				itemCapture_ = item;
			}
			break;
		}
	}
}

void 
UI_Utils::item_StopCapture( itemDef_t *item ) 
{
}


bool 
UI_Utils::item_OwnerDraw_HandleKey( itemDef_t *item, int key ) 
{
	if (item )//&& gDC->ownerDrawHandleKey) 
		return dc_->ownerDrawHandleKey(item->window.ownerDraw, item->window.ownerDrawFlags, &item->special, key);
  
	return false;
}

bool 
UI_Utils::item_ListBox_HandleKey( itemDef_t *item, int key, int down, bool force ) 
{
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>(item->typeData);
	int count = dc_->feederCount(item->special);
	int max, viewmax;

	if( listPtr->flat )
		return item_FlatList_HandleKey( item, key, force );

	if (force || (rect_ContainsPoint(&item->window.rect, dc_->cursorX_, dc_->cursorY_) && 
		(item->window.flags & WINDOW_HASFOCUS))) 
	{
		max = item_ListBox_MaxScroll(item);
		if (item->window.flags & WINDOW_HORIZONTAL) 
		{
			viewmax = (item->window.rect.w / listPtr->elementWidth);
			if ( key == K_LEFTARROW || key == K_KP_LEFTARROW ) 
			{
				if (!listPtr->notselectable) 
				{
					listPtr->cursorPos--;
					if (listPtr->cursorPos < 0) 
						listPtr->cursorPos = 0;
					
					if (listPtr->cursorPos < listPtr->startPos) 
						listPtr->startPos = listPtr->cursorPos;
					
					if (listPtr->cursorPos >= listPtr->startPos + viewmax) 
						listPtr->startPos = listPtr->cursorPos - viewmax + 1;
					
					item->cursorPos = listPtr->cursorPos;
					dc_->feederSelection(item->special, item->cursorPos);
				}
				else 
				{
					listPtr->startPos--;
					if (listPtr->startPos < 0)
						listPtr->startPos = 0;
				}
				return true;
			}
			if ( key == K_RIGHTARROW || key == K_KP_RIGHTARROW ) 
			{
				if (!listPtr->notselectable) {
					listPtr->cursorPos++;
					if (listPtr->cursorPos < listPtr->startPos) 
						listPtr->startPos = listPtr->cursorPos;
					
					if (listPtr->cursorPos >= count) 
						listPtr->cursorPos = count-1;
					
					if (listPtr->cursorPos >= listPtr->startPos + viewmax) 
						listPtr->startPos = listPtr->cursorPos - viewmax + 1;
					
					item->cursorPos = listPtr->cursorPos;
					dc_->feederSelection(item->special, item->cursorPos);
				}
				else 
				{
					listPtr->startPos++;
					if (listPtr->startPos >= count)
						listPtr->startPos = count-1;
				}
				return true;
			}
		}
		else 
		{
			viewmax = (item->window.rect.h / listPtr->elementHeight);
			if ( key == K_UPARROW || key == K_KP_UPARROW ) 
			{
				if (!listPtr->notselectable) 
				{
					listPtr->cursorPos--;
					if (listPtr->cursorPos < 0) 
						listPtr->cursorPos = 0;
					
					if (listPtr->cursorPos < listPtr->startPos) 
						listPtr->startPos = listPtr->cursorPos;
					
					if (listPtr->cursorPos >= listPtr->startPos + viewmax) 
						listPtr->startPos = listPtr->cursorPos - viewmax + 1;
					
					item->cursorPos = listPtr->cursorPos;
					dc_->feederSelection(item->special, item->cursorPos);
				}
				else 
				{
					listPtr->startPos--;
					if (listPtr->startPos < 0)
						listPtr->startPos = 0;
				}
				return true;
			}
			if ( key == K_DOWNARROW || key == K_KP_DOWNARROW ) 
			{
				if (!listPtr->notselectable) 
				{
					listPtr->cursorPos++;
					if (listPtr->cursorPos < listPtr->startPos) 
						listPtr->startPos = listPtr->cursorPos;
					
					if (listPtr->cursorPos >= count) 
						listPtr->cursorPos = count-1;
					
					if (listPtr->cursorPos >= listPtr->startPos + viewmax) 
						listPtr->startPos = listPtr->cursorPos - viewmax + 1;
					
					item->cursorPos = listPtr->cursorPos;
					dc_->feederSelection(item->special, item->cursorPos);
				}
				else 
				{
					listPtr->startPos++;
					if (listPtr->startPos > max)
						listPtr->startPos = max;
				}
				return true;
			}
		}
		// mouse hit
		if (key == K_MOUSE1 || key == K_MOUSE2) 
		{
			if (item->window.flags & WINDOW_LB_LEFTARROW) 
			{
				listPtr->startPos--;
				if (listPtr->startPos < 0) 
					listPtr->startPos = 0;
	
			} 
			else if (item->window.flags & WINDOW_LB_RIGHTARROW) 
			{
				// one down
				listPtr->startPos++;
				if (listPtr->startPos > max) 
					listPtr->startPos = max;
				
			} 
			else if (item->window.flags & WINDOW_LB_PGUP) 
			{
				// page up
				listPtr->startPos -= viewmax;
				if (listPtr->startPos < 0) 
					listPtr->startPos = 0;
				
			} 
			else if (item->window.flags & WINDOW_LB_PGDN) 
			{
				// page down
				listPtr->startPos += viewmax;
				if (listPtr->startPos > max) 
					listPtr->startPos = max;
				
			} 
			else if (item->window.flags & WINDOW_LB_THUMB) 
			{
				// Display_SetCaptureItem(item);
			} 
			else 
			{
				// select an item
				if (dc_->realTime_ < lastListBoxClickTime_ && listPtr->doubleClick) 
					item_RunScript(item, listPtr->doubleClick);
				
				lastListBoxClickTime_ = dc_->realTime_ + DOUBLE_CLICK_DELAY;
				if (item->cursorPos != listPtr->cursorPos) 
				{
					item->cursorPos = listPtr->cursorPos;
					dc_->feederSelection(item->special, item->cursorPos);
				}
			}
			return true;
		}
		if ( key == K_HOME || key == K_KP_HOME) 
		{
			// home
			listPtr->startPos = 0;
			return true;
		}
		if ( key == K_END || key == K_KP_END) 
		{
			// end
			listPtr->startPos = max;
			return true;
		}
		if (key == K_PGUP || key == K_KP_PGUP ) 
		{
			// page up
			if (!listPtr->notselectable) 
			{
				listPtr->cursorPos -= viewmax;
				if (listPtr->cursorPos < 0) 
					listPtr->cursorPos = 0;
				
				if (listPtr->cursorPos < listPtr->startPos) 
					listPtr->startPos = listPtr->cursorPos;
				
				if (listPtr->cursorPos >= listPtr->startPos + viewmax) 
					listPtr->startPos = listPtr->cursorPos - viewmax + 1;
				
				item->cursorPos = listPtr->cursorPos;
				dc_->feederSelection(item->special, item->cursorPos);
			}
			else 
			{
				listPtr->startPos -= viewmax;
				if (listPtr->startPos < 0) 
					listPtr->startPos = 0;
				
			}
			return true;
		}
		if ( key == K_PGDN || key == K_KP_PGDN ) 
		{
			// page down
			if (!listPtr->notselectable) 
			{
				listPtr->cursorPos += viewmax;
				if (listPtr->cursorPos < listPtr->startPos) 
					listPtr->startPos = listPtr->cursorPos;
				
				if (listPtr->cursorPos >= count) 
					listPtr->cursorPos = count-1;
				
				if (listPtr->cursorPos >= listPtr->startPos + viewmax) 
					listPtr->startPos = listPtr->cursorPos - viewmax + 1;
				
				item->cursorPos = listPtr->cursorPos;
				dc_->feederSelection(item->special, item->cursorPos);
			}
			else 
			{
				listPtr->startPos += viewmax;
				if (listPtr->startPos > max) 
					listPtr->startPos = max;
				
			}
			return true;
		}
	}
	return false;
}

bool
UI_Utils::item_YesNo_HandleKey( itemDef_t *item, int key )  
{
	if( item->controlWidth > 0 )
		return item_Switch_HandleKey( item, key );

  if (rect_ContainsPoint(&item->window.rect, dc_->cursorX_, dc_->cursorY_) && 
	  (item->window.flags & WINDOW_HASFOCUS) && item->cvar) 
  {
		if (key == K_MOUSE1 || key == K_ENTER || key == K_MOUSE2 || key == K_MOUSE3) 
		{
			dc_->setCVar(item->cvar, va("%i", !dc_->getCVarValue(item->cvar)));
			return true;
		}
  }
  return false;
}

bool 
UI_Utils::item_Multi_HandleKey( itemDef_t *item, int key ) 
{
	if( item->controlWidth > 0 )
		return item_Choice_HandleKey( item, key );

	multiDef_t *multiPtr = static_cast<multiDef_t*>(item->typeData);
	if (multiPtr) 
	{
	  if (rect_ContainsPoint(&item->window.rect, dc_->cursorX_, dc_->cursorY_) && 
		  (item->window.flags & WINDOW_HASFOCUS) && item->cvar) {
			if (key == K_MOUSE1 || key == K_ENTER || key == K_MOUSE2 || key == K_MOUSE3) {
				int current = item_Multi_FindCvarByValue(item) + 1;
				int max = item_Multi_CountSettings(item);
				if ( current < 0 || current >= max ) {
					current = 0;
				}
				if (multiPtr->strDef) 
				{
					dc_->setCVar(item->cvar, multiPtr->cvarStr[current]);
				} 
				else 
				{
					float value = multiPtr->cvarValue[current];
					if ((static_cast<float>(static_cast<int>(value))) == value) 
					{
						dc_->setCVar(item->cvar, va("%i", static_cast<int>(value) ));
					}
					else 
					{
						dc_->setCVar(item->cvar, va("%f", value ));
					}
				}
				return true;
			}
		}
	}
	return false;
}

bool 
UI_Utils::item_Slider_HandleKey( itemDef_t *item, int key, int down ) 
{
	float x, value, width, work;

	if( item->controlKind == CONTROL_COUNTER )
		return item_Counter_HandleKey( item, key );
	if( item->controlWidth > 0 )
	{
		rectDef_t number;
		item_Slider_NumberRect( item, &number );
		if( number_AskedToType( item, key, number ) )
			return false;
	}
	if( item->controlWidth > 0 && ( key == K_LEFTARROW || key == K_RIGHTARROW ) )
		return item_SliderBar_HandleArrow( item, key );

	//DC->Print("slider handle key\n");
	if (item->window.flags & WINDOW_HASFOCUS && 
		item->cvar && rect_ContainsPoint(&item->window.rect, dc_->cursorX_, dc_->cursorY_)) 
	{
		if (key == K_MOUSE1 || key == K_ENTER || key == K_MOUSE2 || key == K_MOUSE3) 
		{
			editFieldDef_t *editDef = reinterpret_cast<editFieldDef_t*>(item->typeData);
			if (editDef) 
			{
				rectDef_t testRect;
				item_Slider_Track( item, &x, &width );

				testRect = item->window.rect;
				testRect.x = x;
				value = static_cast<float>(SLIDER_THUMB_WIDTH) / 2;
				testRect.x -= value;
				//DC->Print("slider x: %f\n", testRect.x);
				testRect.w = (width + static_cast<float>(SLIDER_THUMB_WIDTH) / 2);
				//DC->Print("slider w: %f\n", testRect.w);
				if (rect_ContainsPoint(&testRect, dc_->cursorX_, dc_->cursorY_)) 
				{
					work = dc_->cursorX_ - x;
					value = work / width;
					value *= (editDef->maxVal - editDef->minVal);
					// vm fuckage
					// value = (((float)(DC->cursorx - x)/ SLIDER_WIDTH) * (editDef->maxVal - editDef->minVal));
					value += editDef->minVal;
					dc_->setCVar(item->cvar, va("%f", value));
					return true;
				}
			}
		}
	}
	return false;
}

int 
UI_Utils::item_Multi_CountSettings( itemDef_t *item ) 
{
	multiDef_t *multiPtr = static_cast<multiDef_t*>(item->typeData);
	if (multiPtr == nullptr) 
	{
		return 0;
	}
	return multiPtr->count;
}

int 
UI_Utils::item_Multi_Current( itemDef_t *item ) 
{
	char buff[1024];
	float value = 0;
	int i;
	multiDef_t *multiPtr = static_cast<multiDef_t*>(item->typeData);
	if (multiPtr) 
	{
		if (multiPtr->strDef) 
		{
			dc_->getCVarString(item->cvar, buff, sizeof(buff));
		} 
		else 
		{
			value = dc_->getCVarValue(item->cvar);
		}
		for (i = 0; i < multiPtr->count; i++) 
		{
			if (multiPtr->strDef) 
			{
				if (Q_stricmp(buff, multiPtr->cvarStr[i]) == 0) 
				{
					return i;
				}
			} 
			else 
			{
 				if (multiPtr->cvarValue[i] == value) 
				{
 					return i;
 				}
 			}
 		}
	}
	return -1;
}

// Index of the current choice, or 0 if the cvar holds none of the choices
int
UI_Utils::item_Multi_FindCvarByValue( itemDef_t *item )
{
	const int current = item_Multi_Current( item );
	return current < 0 ? 0 : current;
}

int 
UI_Utils::item_Slider_OverSlider( itemDef_t *item, float x, float y ) 
{
	rectDef_t r;

	if( item->controlWidth > 0 )
	{
		float trackX, trackWidth;
		item_Control_Rect( item, &r );
		item_Slider_Track( item, &trackX, &trackWidth );
		r.x = trackX - SLIDER_THUMB_WIDTH / 2;
		r.w = trackWidth + SLIDER_THUMB_WIDTH;
		return rect_ContainsPoint( &r, x, y ) ? WINDOW_LB_THUMB : 0;
	}

	r.x = item_Slider_ThumbPosition(item) - (SLIDER_THUMB_WIDTH / 2);
	r.y = item->window.rect.y - 2;
	r.w = SLIDER_THUMB_WIDTH;
	r.h = SLIDER_THUMB_HEIGHT;

	if (rect_ContainsPoint(&r, x, y)) {
		return WINDOW_LB_THUMB;
	}
	return 0;
}

void
UI_Utils::item_Image_Paint( itemDef_t *item ) 
{
	if (item == nullptr) 
		return;

	dc_->drawHandlePic(item->window.rect.x+1, item->window.rect.y+1, item->window.rect.w-2, 
						item->window.rect.h-2, item->asset);
}

void
UI_Utils::item_Init( itemDef_t *item ) 
{
	memset(item, 0, sizeof(itemDef_t));
	item->textscale = 0.55f;
	window_Init(&item->window);
}

itemDef_t*
UI_Utils::menu_FindItemByName( menuDef_t *menu, const char *p )
{
	int i;
	if (menu == nullptr || p == nullptr) 
		return nullptr;
  
	for (i = 0; i < menu->itemCount; i++) 
	{
		if (Q_stricmp(p, menu->items[i]->window.name) == 0) 
		{
			return menu->items[i];
		}
	}

	return nullptr;
}

itemDef_t*
UI_Utils::menu_ClearFocus(menuDef_t *menu) 
{
	int i;
	itemDef_t *ret = nullptr;

	if (menu == nullptr)
		return nullptr;
 
	for( i = 0; i < menu->itemCount; i++ ) 
	{
		if (menu->items[i]->window.flags & WINDOW_HASFOCUS)
			ret = menu->items[i];
 
		menu->items[i]->window.flags &= ~WINDOW_HASFOCUS;
		if (menu->items[i]->leaveFocus) 
			item_RunScript(menu->items[i], menu->items[i]->leaveFocus);
	}
	return ret;
}

void 
UI_Utils::menu_FadeItemByName( menuDef_t *menu, const char *p, bool fadeOut ) 
{
	itemDef_t *item;
	int i;
	int count = menu_ItemsMatchingGroup(menu, p);
	for (i = 0; i < count; i++) 
	{
		item = menu_GetMatchingItemByNumber(menu, i, p);
		if (item != nullptr) 
		{
			if (fadeOut) 
			{
				item->window.flags |= (WINDOW_FADINGOUT | WINDOW_VISIBLE);
				item->window.flags &= ~WINDOW_FADINGIN;
			} 
			else 
			{
				item->window.flags |= (WINDOW_VISIBLE | WINDOW_FADINGIN);
				item->window.flags &= ~WINDOW_FADINGOUT;
			}
		}
	}
}

void 
UI_Utils::menu_ShowItemByName(menuDef_t *menu, const char *p, bool bShow) 
{
	itemDef_t *item;
	int i;
	int count = menu_ItemsMatchingGroup(menu, p);
	for (i = 0; i < count; i++) 
	{
		item = menu_GetMatchingItemByNumber(menu, i, p);
		if (item != nullptr) 
		{
			if (bShow) 
			{
				item->window.flags |= WINDOW_VISIBLE;
			} 
			else 
			{
				item->window.flags &= ~WINDOW_VISIBLE;
				// stop cinematics playing in the window
				if (item->window.cinematic >= 0) 
				{
					dc_->stopCinematic(item->window.cinematic);
					item->window.cinematic = -1;
				}
			}
		}
	}
}

itemDef_t*
UI_Utils::menu_GetMatchingItemByNumber(menuDef_t *menu, int index, const char *name) 
{
	int i;
	int count = 0;
	for (i = 0; i < menu->itemCount; i++) 
	{
		if( Q_stricmp(menu->items[i]->window.name, name) == 0 || 
			(menu->items[i]->window.group && Q_stricmp(menu->items[i]->window.group, name) == 0) ) 
		{
			if (count == index) 
			{
				return menu->items[i];
			}
			count++;
		} 
	}
	return nullptr;
}

void 
UI_Utils::menu_OpenByName(const char *p) 
{
	menu_ActivateByName(p);
}

void 
UI_Utils::menu_CloseByName(const char *p) 
{
	menuDef_t *menu = menu_FindByName(p);
	if (menu != nullptr) 
	{
		menu_RunCloseScript(menu);
		menu->window.flags &= ~(WINDOW_VISIBLE | WINDOW_HASFOCUS);
	}
}

void 
UI_Utils::menu_RunCloseScript(menuDef_t *menu) 
{
	if (menu && (menu->window.flags & WINDOW_VISIBLE) && menu->onClose) 
	{
		itemDef_t item;
		item.parent = menu;
		item_RunScript(&item, menu->onClose);
	}
}

int 
UI_Utils::menu_ItemsMatchingGroup(menuDef_t *menu, const char *name) 
{
	int i;
	int count = 0;
	for (i = 0; i < menu->itemCount; i++) 
	{
		if( Q_stricmp(menu->items[i]->window.name, name) == 0 || 
			(menu->items[i]->window.group && Q_stricmp(menu->items[i]->window.group, name) == 0) ) 
		{
			count++;
		} 
	}
	return count;
}

void 
UI_Utils::menu_TransitionItemByName(menuDef_t *menu, const char *p, rectDef_t rectFrom, rectDef_t rectTo, 
									int time, float amt) 
{
	itemDef_t *item;
	int i;
	int count = menu_ItemsMatchingGroup(menu, p);
	for (i = 0; i < count; i++) 
	{
		item = menu_GetMatchingItemByNumber(menu, i, p);
		if (item != nullptr) 
		{
			item->window.flags |= (WINDOW_INTRANSITION | WINDOW_VISIBLE);
			item->window.offsetTime = time;
			item->window.rectClient = rectFrom;
			item->window.rectEffects = rectTo;
			item->window.rectEffects2.x = abs(rectTo.x - rectFrom.x) / amt;
			item->window.rectEffects2.y = abs(rectTo.y - rectFrom.y) / amt;
			item->window.rectEffects2.w = abs(rectTo.w - rectFrom.w) / amt;
			item->window.rectEffects2.h = abs(rectTo.h - rectFrom.h) / amt;
			item_UpdatePosition(item);
		}
	}
}

void 
UI_Utils::menu_OrbitItemByName(menuDef_t *menu, const char *p, float x, float y, float cx, float cy, int time) 
{
	itemDef_t *item;
	int i;
	int count = menu_ItemsMatchingGroup(menu, p);
	for (i = 0; i < count; i++) 
	{
		item = menu_GetMatchingItemByNumber(menu, i, p);
		if (item != nullptr) 
		{
			item->window.flags |= (WINDOW_ORBITING | WINDOW_VISIBLE);
			item->window.offsetTime = time;
			item->window.rectEffects.x = cx;
			item->window.rectEffects.y = cy;
			item->window.rectClient.x = x;
			item->window.rectClient.y = y;
			item_UpdatePosition(item);
		}
	}
}

// menus
void 
UI_Utils::menu_UpdatePosition( menuDef_t *menu ) 
{
	int i;
	float x, y;

	if (menu == nullptr)
		return;
	  
	x = menu->window.rect.x;
	y = menu->window.rect.y;
	if (menu->window.border != 0) 
	{
		x += menu->window.borderSize;
		y += menu->window.borderSize;
	}

	for (i = 0; i < menu->itemCount; i++) 
	{
		item_SetScreenCoords(menu->items[i], x, y);
	}
}

void 
UI_Utils::menu_PostParse( menuDef_t *menu) 
{
	if (menu == nullptr) 
		return;

	if (menu->fullScreen) 
	{
		menu->window.rect.x = 0;
		menu->window.rect.y = 0;
		menu->window.rect.w = menu->designW > 0 ? menu->designW : 640;
		menu->window.rect.h = menu->designH > 0 ? menu->designH : 480;
	}
	menu_UpdatePosition(menu);
}


void
UI_Utils::menu_CloseAll()
{
	int i;
	for (i = 0; i < menuCount_; i++) 
	{
			menu_RunCloseScript(&menus_[i]);
			menus_[i].window.flags &= ~(WINDOW_HASFOCUS | WINDOW_VISIBLE);
	}
}

menuDef_t*
UI_Utils::menu_FindByName( const char *p ) 
{
	int i;
	for (i = 0; i < menuCount_; i++) 
	{
		if (Q_stricmp(menus_[i].window.name, p) == 0) 
		{
			return &menus_[i];
		} 
	}
	return nullptr;
}

void 
UI_Utils::menu_ShowByName( const char *p ) 
{
	menuDef_t *menu = menu_FindByName(p);
	if (menu) 
		menu_Activate(menu);
}

void 
UI_Utils::menu_CloseCinematics( menuDef_t *menu ) 
{
	if( menu ) 
	{
		int i;
		window_CloseCinematic(&menu->window);
		for (i = 0; i < menu->itemCount; i++) 
		{
			window_CloseCinematic(&menu->items[i]->window);
			if (menu->items[i]->type == ITEM_TYPE_OWNERDRAW) 
			{
				dc_->stopCinematic(0-menu->items[i]->window.ownerDraw);
			}
		}
	}
}


void 
UI_Utils::menu_HandleOOBClick( menuDef_t *menu, int key, int down ) 
{
	if (menu) 
	{
		int i;
		// basically the behaviour we are looking for is if there are windows in the stack.. see if 
		// the cursor is within any of them.. if not close them otherwise activate them and pass the 
		// key on.. force a mouse move to activate focus and script stuff 
		if (down && menu->window.flags & WINDOW_OOB_CLICK) 
		{
			menu_RunCloseScript(menu);
			menu->window.flags &= ~(WINDOW_HASFOCUS | WINDOW_VISIBLE);
		}

		for (i = 0; i < menuCount_; i++) 
		{
			if (menu_OverActiveItem(&menus_[i], dc_->cursorX_, dc_->cursorY_)) 
			{
				menu_RunCloseScript(menu);
				menu->window.flags &= ~(WINDOW_HASFOCUS | WINDOW_VISIBLE);
				menu_Activate(&menus_[i]);
				menu_HandleMouseMove(&menus_[i], dc_->cursorX_, dc_->cursorY_);
				menu_HandleKey(&menus_[i], key, down);
			}
		}
		enterMenuSpace( menu );

		if (display_VisibleMenuCount() == 0) 
		{
//			if (gDC->Pause) {
				dc_->pause(false);
//			}
		}
		display_CloseCinematics();
	}
}

bool 
UI_Utils::menu_OverActiveItem( menuDef_t *menu, float x, float y )
{
	enterMenuSpace( menu );
	x = dc_->cursorX_;
	y = dc_->cursorY_;

 	if (menu && menu->window.flags & (WINDOW_VISIBLE | WINDOW_FORCED)) 
	{
		if (rect_ContainsPoint(&menu->window.rect, x, y)) 
		{
			int i;
			for (i = 0; i < menu->itemCount; i++) 
			{
				// turn off focus each item
				// menu->items[i].window.flags &= ~WINDOW_HASFOCUS;

				if (!(menu->items[i]->window.flags & (WINDOW_VISIBLE | WINDOW_FORCED))) 
					continue;

				if (menu->items[i]->window.flags & WINDOW_DECORATION) 
					continue;

				if (rect_ContainsPoint(&menu->items[i]->window.rect, x, y))
				{
					itemDef_t *overItem = menu->items[i];
					if (overItem->type == ITEM_TYPE_TEXT && overItem->text)
					{
						if (rect_ContainsPoint(item_CorrectedTextRect(overItem), x, y)) 
							return true;
						else 
							continue;
					} 
					else 
						return true;
				}
			}

		}
	}
	return false;
}

menuDef_t*
UI_Utils::menu_GetFocused() 
{
	int i;
	for (i = 0; i < menuCount_; i++) 
	{
	    if( (menus_[i].window.flags & WINDOW_HASFOCUS) && menus_[i].window.flags & WINDOW_VISIBLE) {
		return &menus_[i];
		}
	}
	return nullptr;
}

// Whether the menu hides everything behind it. FULLSCREEN_OUT_OF_GAME menus do so only outside a match.
bool
UI_Utils::menu_CoversDisplay( const menuDef_t *menu )
{
	if( menu->fullScreen != FULLSCREEN_OUT_OF_GAME )
		return menu->fullScreen != FULLSCREEN_NEVER;

	uiClientState_t state;
	GetClientState( &state );
	return state.connState != CA_ACTIVE;
}

bool
UI_Utils::menu_AnyFullScreenVisible() 
{
	int i;
	for (i = 0; i < menuCount_; i++) 
	{
		if( (menus_[i].window.flags & WINDOW_VISIBLE) && menu_CoversDisplay( &menus_[i] ) ) 
		{
			return true;
		}
	}
	return false;
}

menuDef_t*
UI_Utils::menu_ActivateByName( const char *p )
{
	int i;
	menuDef_t *m = nullptr;
	menuDef_t *focus = menu_GetFocused();
	for (i = 0; i < menuCount_; i++) 
	{
		// two menus can have this name, open the first
		if (!m && Q_stricmp(menus_[i].window.name, p) == 0) 
		{
			m = &menus_[i];
			menu_Activate(m);
			if (openMenuCount_ < MAX_OPEN_MENUS && focus != nullptr) 
			{
				menuStack_[openMenuCount_++] = focus;
			}
		} 
		else 
		{
			menus_[i].window.flags &= ~WINDOW_HASFOCUS;
		}
	}
	if( CvarSystem::variableIntegerValue( "ui_debugMouse" ) )
		Common::printf( "ui_debugMouse: open \"%s\" -> %s (cursor %d,%d)\n",
			p, m ? "ok" : "NOT FOUND", dc_->cursorX_, dc_->cursorY_ );
	display_CloseCinematics();
	return m;
}

void 
UI_Utils::menu_Activate( menuDef_t *menu ) 
{
	if( !( menu->window.flags & WINDOW_VISIBLE ) )
	{
		menu->openTime = dc_->realTime_;
		for( int i = 0; i < menu->itemCount; i++ )
		{
			menu->items[i]->window.flags &= ~( WINDOW_HASFOCUS | WINDOW_MOUSEOVER | WINDOW_MOUSEOVERTEXT );
			menu->items[i]->hoverAmount = 0;
		}
	}
	menu->window.flags |= (WINDOW_HASFOCUS | WINDOW_VISIBLE);
	openDropdown_ = nullptr;
	typedItem_ = nullptr;
	frameDrag_ = nullptr;
	if (menu->onOpen) 
	{
		itemDef_t item;
		item.parent = menu;
		item_RunScript(&item, menu->onOpen);
	}

	if (menu->soundName && *menu->soundName) 
	{
//		DC->stopBackgroundTrack();					// you don't want to do this since it will reset s_rawend
		dc_->startBackgroundTrack(menu->soundName, menu->soundName);
	}

	display_CloseCinematics();
}

void 
UI_Utils::menu_New( int handle ) 
{
	if( menuCount_ >= MAX_MENUS )
	{
		pc_SourceError(handle, "more than %d menus, this one is dropped", MAX_MENUS);
		return;
	}

	menuDef_t *menu = &menus_[menuCount_];
	menu_Init(menu);
	if( menu_Parse(handle, menu) ) 
	{
		menu_PostParse(menu);
		menuCount_++;
	}
}

void 
UI_Utils::menu_Init(menuDef_t *menu) 
{
	memset(menu, 0, sizeof(menuDef_t));
	menu->cursorItem = -1;
	menu->anchorH = ANCHOR_CENTER;
	menu->anchorV = ANCHOR_CENTER;
	menu->fadeAmount = dc_->assets_.fadeAmount;
	menu->fadeClamp = dc_->assets_.fadeClamp;
	menu->fadeCycle = dc_->assets_.fadeCycle;
	window_Init(&menu->window);
}

bool 
UI_Utils::menu_Parse( int handle, menuDef_t *menu ) 
{
	bindStatics();

	UI_PrecompilerTools::PC_Token  token;
//	keywordHash_t *key;

	if (!precomp_.readTokenHandle(handle, &token))
		return false;
	if (*token.string_ != '{')
		return false;
    
	while ( true ) 
	{
		memset(&token, 0, sizeof(UI_PrecompilerTools::PC_Token ));
		if (!precomp_.readTokenHandle(handle, &token)) 
		{
			pc_SourceError(handle, "end of file inside menu\n");
			return false;
		}

		if (*token.string_ == '}') 
			return true;

		KeywordHash* key = hashUtils_->findMenuKeyword( token.string_ );

		if (!key)
		{
			pc_SourceError(handle, "unknown menu keyword %s", token.string_);
			continue;
		}
		if ( !key->func(reinterpret_cast<itemDef_t*>(menu), handle) ) 
		{
			pc_SourceError(handle, "couldn't parse menu keyword %s", token.string_);
			return false;
		}
	}
	return false; 	// bk001205 - LCC missing return value
}


void 
UI_Utils::menu_Paint( menuDef_t *menu, bool forcePaint ) 
{
	int i;

	if (menu == nullptr) 
		return;

	if (!(menu->window.flags & WINDOW_VISIBLE) &&  !forcePaint) 
		return;

	if (menu->window.ownerDrawFlags /*&& gDC->ownerDrawVisible*/ && !dc_->ownerDrawVisible(menu->window.ownerDrawFlags)) 
		return;
	
	if (forcePaint) 
	{
		menu->window.flags |= WINDOW_FORCED;
	}

	enterMenuSpace( menu );

	dc_->alphaScale_ = 1;
	if( menu->fadeInTime > 0 )
		dc_->alphaScale_ = easeInOut( static_cast<float>( dc_->realTime_ - menu->openTime ) / menu->fadeInTime );
	dc_->setColor( nullptr );

	// draw the background if necessary
	if (menu->fullScreen && menu->window.background) 
	{
		// implies a background shader
		// FIXME: make sure we have a default shader if fullscreen is set with no background
		dc_->drawHandlePic( 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, menu->window.background );
	} 
	else if (menu->window.background) 
	{
		// this allows a background shader without being full screen
		//Menus::drawHandlePic(menu->window.rect.x, menu->window.rect.y, menu->window.rect.w, menu->window.rect.h, menu->backgroundShader);
	}

	// paint the background and or border
	window_Paint(&menu->window, menu->fadeAmount, menu->fadeClamp, menu->fadeCycle );

	menu_Layout( menu );

	for( i = 0; i < menu->itemCount; i++ )
	{
		item_Paint(menu->items[i]);
	}

	dc_->boldText_ = false;
	menu_PaintFrameBars( menu );

	if (debugMode_) 
	{
		vec4_t color;
		color[0] = color[2] = color[3] = 1;
		color[1] = 0;
		dc_->drawRect(menu->window.rect.x, menu->window.rect.y, menu->window.rect.w, menu->window.rect.h, 1, color);
	}

	if( openDropdown_ && openDropdown_->parent == menu )
		item_Dropdown_PaintList( openDropdown_ );

	dc_->alphaScale_ = 1;
	dc_->setColor( nullptr );
}

void
UI_Utils::menu_CacheContents( menuDef_t *menu ) 
{
	if( menu ) 
	{
		int i;
		window_CacheContents( &menu->window );
		for( i = 0; i < menu->itemCount; i++ ) 
		{
			item_CacheContents(menu->items[i]);
		}

		if( menu->soundName && *menu->soundName ) 
		{
			dc_->registerSound(menu->soundName, false);
		}
	}
}


void 
UI_Utils::menu_HandleMouseMove( menuDef_t *menu, float x, float y ) 
{
	if (menu == nullptr) 
		return;
	
	if (!(menu->window.flags & (WINDOW_VISIBLE | WINDOW_FORCED)))
		return;

	enterMenuSpace( menu );
	pointerLed_ = true;
	menu_PointAt( menu, dc_->cursorX_, dc_->cursorY_ );
}

// Gives the focus to the item at this point of the menu and removes the mouse-over from the others.
void
UI_Utils::menu_PointAt( menuDef_t *menu, float x, float y ) 
{
	
	if (itemCapture_) 
	{
		//Item_MouseMove(itemCapture, x, y);
		return;
	}

	if (waitingForKey_ || editingField_ || openDropdown_ || frameDrag_) {
		return;
	}

	int i, pass;
	bool focusSet = false;
	itemDef_t *overItem;

	// FIXME: this is the whole issue of focus vs. mouse over.. 
	// need a better overall solution as i don't like going through everything twice
	for (pass = 0; pass < 2; pass++) 
	{
		for (i = 0; i < menu->itemCount; i++) 
		{
			// turn off focus each item
			// menu->items[i].window.flags &= ~WINDOW_HASFOCUS;

			if (!(menu->items[i]->window.flags & (WINDOW_VISIBLE | WINDOW_FORCED))) 
				continue;

			// items can be enabled and disabled based on cvars
			if (menu->items[i]->cvarFlags & (CVAR_ENABLE | CVAR_DISABLE) && 
				!item_EnableShowViaCvar(menu->items[i], CVAR_ENABLE)) 
			{
				continue;
			}

			if (menu->items[i]->cvarFlags & (CVAR_SHOW | CVAR_HIDE) && 
				!item_EnableShowViaCvar(menu->items[i], CVAR_SHOW)) 
			{
				continue;
			}

			if (rect_ContainsPoint(&menu->items[i]->window.rect, x, y)) 
			{
				if (pass == 1) 
				{
					overItem = menu->items[i];
					if (overItem->type == ITEM_TYPE_TEXT && overItem->text) 
					{
						if (!rect_ContainsPoint(item_CorrectedTextRect(overItem), x, y)) 
							continue;
					}
					// if we are over an item
					if (isVisible(overItem->window.flags)) 
					{
						// different one
						item_MouseEnter(overItem, x, y);
						// Item_SetMouseOver(overItem, true);

						// if item is not a decoration see if it can take focus
						if (!focusSet)
							focusSet = item_SetFocus(overItem, x, y);
					}
				}
			} 
			else if (menu->items[i]->window.flags & WINDOW_MOUSEOVER) 
			{
				item_MouseLeave(menu->items[i]);
				item_SetMouseOver(menu->items[i], false);
			}
		}
	}
}

void 
UI_Utils::menu_HandleKey( menuDef_t *menu, int key, int down ) 
{
	if( down && !( key >= K_MOUSE1 && key <= K_MOUSE5 ) && key != K_MWHEELUP && key != K_MWHEELDOWN )
		pointerLed_ = false;

	int i;
	itemDef_t *item = nullptr;
	bool inHandler = false;

	bindStatics();

	if (inHandler) 
		return;

	enterMenuSpace( menu );

	inHandler = true;
	if (waitingForKey_) 
	{
		item_Bind_HandleKey(bindItem_, key, down);
		inHandler = false;
		return;
	}

	if (down && number_TypeKey(key)) 
	{
		inHandler = false;
		return;
	}

	if (editingField_ && down) 
	{
		if (!item_TextField_HandleKey(editItem_, key)) 
		{
			editingField_ = false;
			editItem_ = nullptr;
			inHandler = false;
			return;
		} 
		else if (key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3) 
		{
			editingField_ = false;
			editItem_ = nullptr;
			display_MouseMove(nullptr, dc_->cursorX_, dc_->cursorY_);
		} 
		else if (key == K_TAB || key == K_UPARROW || key == K_DOWNARROW) 
		{
			return;
		}
	}

	if (menu == nullptr) 
	{
		inHandler = false;
		return;
	}

	if (down && dropdown_HandleKey(menu, key)) 
	{
		inHandler = false;
		return;
	}

	if (down && (key == K_MWHEELUP || key == K_MWHEELDOWN)) 
	{
		// scroll the list under the mouse
		for (i = menu->itemCount - 1; i >= 0; i--) 
		{
			itemDef_t *over = menu->items[i];
			if (over->type != ITEM_TYPE_LISTBOX || !(over->window.flags & WINDOW_VISIBLE) || !over->typeData ||
				!static_cast<listBoxDef_t*>(over->typeData)->flat ||
				!rect_ContainsPoint(&over->window.rect, dc_->cursorX_, dc_->cursorY_)) 
				continue;

			if (item_FlatList_Wheel(over, key)) 
			{
				inHandler = false;
				return;
			}
		}
	}

	if (menu_Frame_HandleKey(menu, key, down)) 
	{
		menu_Layout(menu);
		menu_HandleMouseMove(menu, dc_->cursorX_, dc_->cursorY_);
		inHandler = false;
		return;
	}

		// see if the mouse is within the window bounds and if so is this a mouse click
	if (down && !(menu->window.flags & WINDOW_POPUP) && !rect_ContainsPoint(&menu->window.rect, dc_->cursorX_, dc_->cursorY_)) 
	{
		static bool inHandleKey = false;
		// bk001206 - parentheses
		if (!inHandleKey && ( key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3 ) ) 
		{
			inHandleKey = true;
			menu_HandleOOBClick(menu, key, down);
			inHandleKey = false;
			inHandler = false;
			return;
		}
	}

	// get the item with focus
	for (i = 0; i < menu->itemCount; i++) 
	{
		if (menu->items[i]->window.flags & WINDOW_HASFOCUS) 
		{
			item = menu->items[i];
		}
	}

	// Escape is for the menu
	if (item != nullptr && key != K_ESCAPE) 
	{
		if (item_HandleKey(item, key, down)) 
		{
			item_Action(item);
			inHandler = false;
			return;
		}
	}

	if (!down) 
	{
		inHandler = false;
		return;
	}

	// default handling
	switch ( key ) 
	{
		case K_F11:
			if (dc_->getCVarValue("developer")) 
			{
				debugMode_ ^= 1;
			}
			break;

		case K_F12:
			if (dc_->getCVarValue("developer")) 
				dc_->executeText(EXEC_APPEND, "screenshot\n");
			break;
		case K_KP_UPARROW:
		case K_UPARROW:
			menu_SetPrevCursorItem(menu);
			break;

		case K_ESCAPE:
			if (!waitingForKey_ && menu->onESC) 
			{
				itemDef_t it;
				it.parent = menu;
				item_RunScript(&it, menu->onESC);
			}
			break;
		case K_TAB:
		case K_KP_DOWNARROW:
		case K_DOWNARROW:
			menu_SetNextCursorItem(menu);
			break;

		case K_MOUSE1:
		case K_MOUSE2:
			if (item) 
			{
				if( CvarSystem::variableIntegerValue( "ui_debugMouse" ) )
					Common::printf( "ui_debugMouse: click key=%d item=\"%s\" cursor=%d,%d rect=%.0f,%.0f %.0fx%.0f hit=%d\n",
						key,
						item->window.name ? item->window.name : "?",
						dc_->cursorX_, dc_->cursorY_,
						item->window.rect.x, item->window.rect.y,
						item->window.rect.w, item->window.rect.h,
						rect_ContainsPoint( &item->window.rect, dc_->cursorX_, dc_->cursorY_ ) ? 1 : 0 );
				if (item->type == ITEM_TYPE_TEXT) 
				{
					if (rect_ContainsPoint(item_CorrectedTextRect(item), dc_->cursorX_, dc_->cursorY_)) 
					{
						item_Action(item);
					}
				} 
				else if (item->type == ITEM_TYPE_EDITFIELD || item->type == ITEM_TYPE_NUMERICFIELD) 
				{
					if (rect_ContainsPoint(&item->window.rect, dc_->cursorX_, dc_->cursorY_)) {
						item->cursorPos = 0;
						editingField_ = true;
						editItem_ = item;
						dc_->setOverstrikeMode(true);
					}
				} 
				else 
				{
					if (rect_ContainsPoint(&item->window.rect, dc_->cursorX_, dc_->cursorY_)) 
					{
						item_Action(item);
					}
				}
			}
			else if( CvarSystem::variableIntegerValue( "ui_debugMouse" ) )
				Common::printf( "ui_debugMouse: click key=%d with no focused item (cursor %d,%d)\n",
					key, dc_->cursorX_, dc_->cursorY_ );
			break;

		case K_JOY1:
		case K_JOY2:
		case K_JOY3:
		case K_JOY4:
		case K_AUX1:
		case K_AUX2:
		case K_AUX3:
		case K_AUX4:
		case K_AUX5:
		case K_AUX6:
		case K_AUX7:
		case K_AUX8:
		case K_AUX9:
		case K_AUX10:
		case K_AUX11:
		case K_AUX12:
		case K_AUX13:
		case K_AUX14:
		case K_AUX15:
		case K_AUX16:
			break;
		case K_KP_ENTER:
		case K_ENTER:
			if (item) 
			{
				if (item->type == ITEM_TYPE_EDITFIELD || item->type == ITEM_TYPE_NUMERICFIELD) 
				{
					item->cursorPos = 0;
					editingField_ = true;
					editItem_ = item;
					dc_->setOverstrikeMode(true);
				} 
				else 
				{
					item_Action(item);
				}
			}
			break;
	}
	inHandler = false;
}

itemDef_t* 
UI_Utils::menu_SetNextCursorItem( menuDef_t *menu ) 
{
	return menu_StepCursorItem( menu, 1 );
}

// Moves the focus to the next (step 1) or previous (step -1) item that accepts it and wraps around at
// both ends of the menu.
itemDef_t*
UI_Utils::menu_StepCursorItem( menuDef_t *menu, int step ) 
{
	int start = step > 0 ? -1 : menu->itemCount;

	for (int i = 0; i < menu->itemCount; i++) 
	{
		if (menu->items[i]->window.flags & WINDOW_HASFOCUS) 
			start = i;
	}

	for (int n = 1; n <= menu->itemCount; n++) 
	{
		const int i = (start + step * n + menu->itemCount) % menu->itemCount;
		itemDef_t *item = menu->items[i];

		if (item_SetFocus(item, dc_->cursorX_, dc_->cursorY_)) 
		{
			menu->cursorItem = i;
			// may need to scroll to it
			menu_Layout(menu);
			menu_PointAt(menu, item->window.rect.x + 1, item->window.rect.y + 1);
			return item;
		}
	}
	return nullptr;
}


itemDef_t* 
UI_Utils::menu_SetPrevCursorItem( menuDef_t *menu ) 
{
	return menu_StepCursorItem( menu, -1 );
}

int
UI_Utils::menu_Count() const	
{
	return menuCount_;
}

void 
UI_Utils::menu_Reset() 
{
	menuCount_ = 0;
}

void 
UI_Utils::menu_PaintAll() 
{
	int i;
	if (captureTool_) 
	{
		enterMenuSpace( itemCapture_ ? static_cast<menuDef_t*>( itemCapture_->parent ) : nullptr );
		captureTool_->capture();
	}

	for (i = 0; i < menuCount_; i++) 
	{
		menu_Paint(&menus_[i], false);
	}
	enterMenuSpace( nullptr );

	if (debugMode_) 
	{
		vec4_t v = {1, 1, 1, 1};
		dc_->drawText(5, 25, .5, v, va("fps: %f", dc_->fps_), 0, 0, 0);
	}
}

itemDef_t* 
UI_Utils::menu_GetFocusedItem( menuDef_t *menu ) 
{
	int i;
	if (menu) 
	{
		for (i = 0; i < menu->itemCount; i++) 
		{
			if (menu->items[i]->window.flags & WINDOW_HASFOCUS) 
			{
				return menu->items[i];
			}
		}
	}
	return nullptr;
}

void 
UI_Utils::menu_ScrollFeeder( menuDef_t *menu, int feeder, int down ) 
{
	if (menu) 
	{
		int i;
		for (i = 0; i < menu->itemCount; i++) 
		{
			if (menu->items[i]->special == feeder) 
			{
				item_ListBox_HandleKey(menu->items[i], (down) ? K_DOWNARROW : K_UPARROW, 1, true);
				return;
			}
		}
	}
}

void 
UI_Utils::menu_SetFeederSelection( menuDef_t *menu, int feeder, int index, const char *name ) 
{
	if (menu == nullptr) 
	{
		if (name == nullptr) 
		{
			menu = menu_GetFocused();
		} 
		else 
		{
			menu = menu_FindByName(name);
		}
	}

	if (menu) 
	{
		for (int i = 0; i < menu->itemCount; i++) 
		{
			if (menu->items[i]->special == feeder) 
			{
				if (index == 0) 
				{
					listBoxDef_t *listPtr = static_cast<listBoxDef_t*>(menu->items[i]->typeData);
					listPtr->cursorPos = 0;
					listPtr->startPos = 0;
				}
				menu->items[i]->cursorPos = index;
				dc_->feederSelection(menu->items[i]->special, menu->items[i]->cursorPos);
				return;
			}
		}
	}
}

itemDef_t* 
UI_Utils::menu_HitTest( menuDef_t *menu, float x, float y )
{
	int i;
	for (i = 0; i < menu->itemCount; i++) 
	{
	    if (rect_ContainsPoint(&menu->items[i]->window.rect, x, y)) 
			return menu->items[i];
	}
	return nullptr;
}

void 
UI_Utils::display_CloseCinematics() 
{
	int i;
	for (i = 0; i < menuCount_; i++) 
	{
		menu_CloseCinematics(&menus_[i]);
	}
}

int 
UI_Utils::display_VisibleMenuCount() 
{
	int i, count;
	count = 0;
	for (i = 0; i < menuCount_; i++) 
	{
		if (menus_[i].window.flags & (WINDOW_FORCED | WINDOW_VISIBLE)) 
		{
			count++;
		}
	}
	return count;
}

void 
UI_Utils::display_CacheAll() 
{
	int i;
	for (i = 0; i < menuCount_; i++) 
	{
		menu_CacheContents(&menus_[i]);
	}
}

void 
UI_Utils::display_HandleKey( int key, bool down, int x, int y ) 
{
	menuDef_t *menu = reinterpret_cast<menuDef_t*>(display_CaptureItem(x, y));
	if (menu == nullptr)  
		menu = menu_GetFocused();

	if (menu) 
		menu_HandleKey(menu, key, down );
}

void* 
UI_Utils::display_CaptureItem( int x, int y ) 
{
	int i;

	for (i = 0; i < menuCount_; i++) 
	{
		// turn off focus each item
		// menu->items[i].window.flags &= ~WINDOW_HASFOCUS;
		enterMenuSpace( &menus_[i] );
		if (rect_ContainsPoint(&menus_[i].window.rect, dc_->cursorX_, dc_->cursorY_)) 
			return &menus_[i];
	}
	enterMenuSpace( nullptr );
	return nullptr;
}

UI_DisplayContext* 
UI_Utils::display_GetContext() 
{
	return dc_.get();
}

int 
UI_Utils::display_CursorType(int x, int y) 
{
	int i;
	for (i = 0; i < menuCount_; i++) 
	{
		rectDef_t r2;
		r2.x = menus_[i].window.rect.x - 3;
		r2.y = menus_[i].window.rect.y - 3;
		r2.w = r2.h = 7;
		if (rect_ContainsPoint(&r2, x, y))
			return CURSOR_SIZER;
	}
	return CURSOR_ARROW;
}

// FIXME: 
bool 
UI_Utils::display_MouseMove( void *p, int x, int y ) 
{
	int i;
	menuDef_t *menu = reinterpret_cast<menuDef_t*>(p);

	bindStatics();

	if (menu == nullptr) 
	{
		menu = menu_GetFocused();
		if (menu) 
		{
			if (menu->window.flags & WINDOW_POPUP) 
			{
				menu_HandleMouseMove(menu, x, y);
				return true;
			}
		}
		for (i = 0; i < menuCount_; i++) 
			menu_HandleMouseMove(&menus_[i], x, y);
	} 
	else 
	{
		menu->window.rect.x += x;
		menu->window.rect.y += y;
		menu_UpdatePosition(menu);
	}
 	return true;
}

bool 
UI_Utils::display_KeyBindPending() const
{
	return waitingForKey_;
}

void 
UI_Utils::pc_SourceError(int handle, char *format, ...) 
{
	int line;
	char filename[128];
	va_list argptr;
	static char string[4096];

	va_start (argptr, format);
	Q_vsnprintf (string, sizeof(string), format, argptr);
	va_end (argptr);

	filename[0] = '\0';
	line = 0;
	precomp_.sourceFileAndLine(handle, filename, &line);

	Common::printf(S_COLOR_RED "ERROR: %s, line %d: %s\n", filename, line, string);
}

bool 
UI_Utils::pc_Float_Parse( int handle, float *f ) 
{
	UI_PrecompilerTools::PC_Token  token;
	int negative = false;

	if (!precomp_.readTokenHandle(handle, &token))
		return false;
	if (token.string_[0] == '-') 
	{
		if (!precomp_.readTokenHandle(handle, &token))
			return false;
		negative = true;
	}
	if (token.type_ != UI_PrecompilerTools::TT_NUMBER) 
	{
		pc_SourceError(handle, "expected float but found %s\n", token.string_);
		return false;
	}
	if (negative)
		*f = -token.floatvalue_;
	else
		*f = token.floatvalue_;
	return true;
}

bool 
UI_Utils::pc_Color_Parse( int handle, vec4_t *c ) 
{
	int i;
	float f;

	for (i = 0; i < 4; i++) 
	{
		if (!pc_Float_Parse(handle, &f)) 
		{
			return false;
		}
		(*c)[i] = f;
	}
	return true;
}

bool 
UI_Utils::pc_Int_Parse( int handle, int *i )
{
	UI_PrecompilerTools::PC_Token  token;
	int negative = false;

	if (!precomp_.readTokenHandle(handle, &token))
		return false;
	if (token.string_[0] == '-') 
	{
		if (!precomp_.readTokenHandle(handle, &token))
			return false;
		negative = true;
	}
	if (token.type_ != UI_PrecompilerTools::TT_NUMBER) 
	{
		pc_SourceError(handle, "expected integer but found %s\n", token.string_);
		return false;
	}
	*i = token.intvalue_;
	if (negative)
		*i = - *i;
	return true;
}

bool 
UI_Utils::pc_Rect_Parse( int handle, rectDef_t *r ) 
{
	if (pc_Float_Parse(handle, &r->x)) 
	{
		if (pc_Float_Parse(handle, &r->y)) 
		{
			if (pc_Float_Parse(handle, &r->w)) 
			{
				if (pc_Float_Parse(handle, &r->h)) 
					return true;
			}
		}
	}
	return false;
}

bool 
UI_Utils::pc_String_Parse(int handle, const char **out) 
{
	UI_PrecompilerTools::PC_Token  token;

	if (!precomp_.readTokenHandle(handle, &token))
		return false;
	
	*(out) = string_Alloc(token.string_);
    return true;
}

bool 
UI_Utils::pc_Script_Parse(int handle, const char **out) 
{
	char script[1024];
	UI_PrecompilerTools::PC_Token  token;

	memset(script, 0, sizeof(script));
	// scripts start with { and have ; separated command lists.. commands are command, arg.. 
	// basically we want everything between the { } as it will be interpreted at run time
  
	if (!precomp_.readTokenHandle(handle, &token))
		return false;
	if (Q_stricmp(token.string_, "{") != 0) {
	    return false;
	}

	while ( true ) {
		if (!precomp_.readTokenHandle(handle, &token))
			return false;

		if (Q_stricmp(token.string_, "}") == 0) {
			*out = string_Alloc(script);
			return true;
		}

		if (token.string_[1] != '\0') {
			Q_strcat(script, 1024, va("\"%s\"", token.string_));
		} else {
			Q_strcat(script, 1024, token.string_);
		}
		Q_strcat(script, 1024, " ");
	}
	return false; 	// bk001105 - LCC   missing return value
}

bool 
UI_Utils::float_Parse( char **p, float *f ) 
{
	char	*token;
	token = COM_ParseExt(p, false);
	if (token && token[0] != 0) 
	{
		*f = atof(token);
		return true;
	} 
	else
		return false;
}

bool 
UI_Utils::color_Parse( char **p, vec4_t *c ) 
{
	int i;
	float f;

	for (i = 0; i < 4; i++) 
	{
		if (!float_Parse(p, &f)) 
			return false;

		(*c)[i] = f;
	}
	return true;
}

bool 
UI_Utils::int_Parse( char **p, int *i ) 
{
	char	*token;
	token = COM_ParseExt(p, false);

	if (token && token[0] != 0) 
	{
		*i = atoi(token);
		return true;
	} 
	else
		return false;
}

bool 
UI_Utils::rect_Parse( char **p, rectDef_t *r ) 
{
	if (float_Parse(p, &r->x)) 
	{
		if (float_Parse(p, &r->y)) 
		{
			if (float_Parse(p, &r->w)) 
			{
				if (float_Parse(p, &r->h))
					return true;
			}
		}
	}
	return false;
}

bool 
UI_Utils::string_Parse(char **p, const char **out) 
{
	char *token;

	token = COM_ParseExt(p, false);
	if (token && token[0] != 0) 
	{
		*(out) = string_Alloc(token);
		return true;
	}
	return false;
}


void 
UI_Utils::fade(int *flags, float *f, float clamp, int *nextTime, int offsetTime, bool bFlags, float fadeAmount) 
{
	if (*flags & (WINDOW_FADINGOUT | WINDOW_FADINGIN)) 
	{
		if (dc_->realTime_ > *nextTime) 
		{
			*nextTime = dc_->realTime_ + offsetTime;
			if (*flags & WINDOW_FADINGOUT) 
			{
				*f -= fadeAmount;
				if (bFlags && *f <= 0.0) 
				{
					*flags &= ~(WINDOW_FADINGOUT | WINDOW_VISIBLE);
				}
			} 
			else 
			{
				*f += fadeAmount;
				if (*f >= clamp) 
				{
					*f = clamp;
					if (bFlags) 
					{
						*flags &= ~WINDOW_FADINGIN;
					}
				}
			}
		}
	}
}

bool 
UI_Utils::rect_ContainsPoint( const rectDef_t *rect, float x, float y ) 
{
	if (rect) 
	{
		if (x > rect->x && x < rect->x + rect->w && y > rect->y && y < rect->y + rect->h)
			return true;
	}
	return false;
}

void 
UI_Utils::toWindowCoords( float *x, float *y, windowDef_t *window ) 
{
	if (window->border != 0) 
	{
		*x += window->borderSize;
		*y += window->borderSize;
	} 
	*x += window->rect.x;
	*y += window->rect.y;
}

void 
UI_Utils::rect_ToWindowCoords( rectDef_t *rect, windowDef_t *window ) 
{
	toWindowCoords(&rect->x, &rect->y, window);
}

// menu = nullptr selects the 640x480 space
void
UI_Utils::enterMenuSpace( const menuDef_t *menu )
{
	const float vidW = dc_->glConfig_.vidWidth;
	const float vidH = dc_->glConfig_.vidHeight;
	float w = SCREEN_WIDTH;
	float h = SCREEN_HEIGHT;
	int anchorH = ANCHOR_CENTER;
	int anchorV = ANCHOR_CENTER;

	dc_->spaceDesigned_ = menu && menu->designW > 0 && menu->designH > 0;
	dc_->spaceFill_ = false;
	dc_->spaceFillHeight_ = false;
	if( dc_->spaceDesigned_ )
	{
		w = menu->designW;
		h = menu->designH;
		anchorH = menu->anchorH;
		anchorV = menu->anchorV;
	}

	float scale = vidW / w < vidH / h ? vidW / w : vidH / h;
	if( scale <= 0 )
		scale = 1;
	dc_->spaceScale_ = scale;
	dc_->spaceX_ = 0.5f * anchorH * ( vidW - w * scale );
	dc_->spaceY_ = 0.5f * anchorV * ( vidH - h * scale );

	dc_->cursorX_ = static_cast<int>( floorf( ( dc_->cursorPxX_ - dc_->spaceX_ ) / scale ) );
	dc_->cursorY_ = static_cast<int>( floorf( ( dc_->cursorPxY_ - dc_->spaceY_ ) / scale ) );
}

// menu units to display pixels, at least 1 pixel in a menu with a designSize
float
UI_Utils::unitsToPixels( float size ) const
{
	if( !dc_->spaceDesigned_ )
		return size * ( dc_->xScale_ < dc_->yScale_ ? dc_->xScale_ : dc_->yScale_ );
	if( size <= 0 )
		return 0;
	const float pixels = floorf( size * dc_->spaceScale_ + 0.5f );
	return pixels < 1 ? 1 : pixels;
}

// Moves the corner of a letter to a whole pixel but keeps its size, so that its shape does not change.
void
UI_Utils::adjustGlyphFrom640( float *x, float *y, float *w, float *h )
{
	if( !dc_->spaceDesigned_ )
	{
		adjustFrom640( x, y, w, h );
		return;
	}
	*x = floorf( dc_->spaceX_ + *x * dc_->spaceScale_ + 0.5f );
	*y = floorf( dc_->spaceY_ + *y * dc_->spaceScale_ + 0.5f );
	*w *= dc_->spaceScale_;
	*h *= dc_->spaceScale_;
}

void 
UI_Utils::adjustFrom640( float *x, float *y, float *w, float *h ) 
{
	if( dc_->spaceDesigned_ )
	{
		if( dc_->spaceFill_ )
		{
			*x = 0;
			*y = 0;
			*w = dc_->glConfig_.vidWidth;
			*h = dc_->glConfig_.vidHeight;
			return;
		}
		// round both sides, else there are gaps
		const float x0 = floorf( dc_->spaceX_ + *x * dc_->spaceScale_ + 0.5f );
		const float y0 = dc_->spaceFillHeight_ ? 0 : floorf( dc_->spaceY_ + *y * dc_->spaceScale_ + 0.5f );
		const float x1 = floorf( dc_->spaceX_ + ( *x + *w ) * dc_->spaceScale_ + 0.5f );
		const float y1 = dc_->spaceFillHeight_ ? dc_->glConfig_.vidHeight : floorf( dc_->spaceY_ + ( *y + *h ) * dc_->spaceScale_ + 0.5f );
		*x = x0;
		*y = y0;
		*w = ( *w > 0 && x1 <= x0 ) ? 1 : x1 - x0;
		*h = ( *h > 0 && y1 <= y0 ) ? 1 : y1 - y0;
		return;
	}

	float scale = dc_->xScale_ < dc_->yScale_ ? dc_->xScale_ : dc_->yScale_;

	// Corner chips (anniversary banner): touch the right/left of the 640 box and sit
	// in that half so they pin to the screen edge; the centred menu block is unchanged.
	if( *x <= 0 && *x + *w >= 640 )
	{
		*x *= dc_->xScale_;
		*w *= dc_->xScale_;
	}
	else if( *x + *w >= 640 && *x >= 480 )
	{
		*x = dc_->glConfig_.vidWidth - ( 640.0f - *x ) * scale;
		*w *= scale;
	}
	else if( *x <= 0 && *x + *w <= 160 )
	{
		*x *= scale;
		*w *= scale;
	}
	else
	{
		*x = *x * scale + 0.5f * ( dc_->glConfig_.vidWidth - 640.0f * scale );
		*w *= scale;
	}

	if( *y <= 0 && *y + *h >= 480 )
	{
		*y *= dc_->yScale_;
		*h *= dc_->yScale_;
	}
	else if( *y + *h >= 480 && *y >= 360 )
	{
		*y = dc_->glConfig_.vidHeight - ( 480.0f - *y ) * scale;
		*h *= scale;
	}
	else if( *y <= 0 && *y + *h <= 160 )
	{
		*y *= scale;
		*h *= scale;
	}
	else
	{
		*y = *y * scale + 0.5f * ( dc_->glConfig_.vidHeight - 480.0f * scale );
		*h *= scale;
	}
}

void 
UI_Utils::lerpColor( const vec4_t a, const vec4_t b, vec4_t c, float t )
{
	int i;

	// lerp and clamp each component
	for (i=0; i<4; i++)
	{
		c[i] = a[i] + t*(b[i]-a[i]);
		if (c[i] < 0)
			c[i] = 0;
		else if (c[i] > 1.0)
			c[i] = 1.0;
	}
}

bool
UI_Utils::isVisible( int flags ) 
{
	return (flags & WINDOW_VISIBLE && !(flags & WINDOW_FADINGOUT));
}

vec4_t* 
UI_Utils::createColourVector( float r, float g, float b, float a, vec4_t* pVector )
{
	// assign
	colourVector_[0] = r;
	colourVector_[1] = g;
	colourVector_[2] = b;
	colourVector_[3] = a;

	// also copy into provided char array pointer?
	if( pVector )
	{
		// duplicate
		memcpy( pVector, colourVector_, sizeof( colourVector_ ) );
	}

	// return common ptr
	return &colourVector_;
}


unsigned char* 
UI_Utils::createColourChar( unsigned char r, unsigned char g, unsigned char b, unsigned char a, unsigned char* pArray )
{
	// assign
	colourCharArray_[0] = r;
	colourCharArray_[1] = g;
	colourCharArray_[2] = b;
	colourCharArray_[3] = a;

	// also copy into provided char array pointer?
	if( pArray )
	{
		// duplicate
		memcpy( pArray, colourCharArray_, sizeof( colourCharArray_ ) );
	}

	// return common ptr
	return &colourCharArray_[0];
}

void
UI_Utils::verticalGradient_Paint(rectDef_t *rect, vec4_t color) 
{
	// vertical gradient takes two paints
	dc_->setColor( color );
	dc_->drawHandlePic( rect->x, rect->y, rect->w, rect->h, dc_->assets_.verticalGradient );
	dc_->setColor( nullptr );
}

void 
UI_Utils::drawStringNewAlpha( int x, int y, const char * pText, float alpha, textJustify_t formatting )
{
	// just use default extra parameters
	drawStringNew( x, y, 0.5f, *createColourVector(1,1,1,alpha,nullptr), pText, 0, 0, 3, formatting );
}

void 
UI_Utils::drawStringNewColour( int x, int y, const char * pText, vec4_t colour, textJustify_t formatting )
{
	// just use default extra parameters
	drawStringNew( x, y, 0.5f, colour, pText, 0, 0, 3, formatting );
}

void 
UI_Utils::drawStringNewBasic( int x, int y, float scale, const char * pText )
{
	// fill in a few parameters for us
	drawStringNew( x, y, scale, *createColourVector(1,1,1,1,nullptr), pText, 0, 0, ITEM_TEXTSTYLE_SHADOWED, LEFT_JUSTIFY );
}


void 
UI_Utils::drawStringNew( int x, int y, float scale, vec4_t colour, const char * pText, int hSpacing, int numChars, 
						 int style, textJustify_t formatting )
{
	int xPos = x;
	int yPos = y;
	int textWidth = 0;
	int textHeight = 0;

	// can't do anything without a device
	if( !dc_ )
		return;

	// get the width and height of this text
	textWidth = dc_->textWidth( pText, scale, 0 );
	textHeight = dc_->textHeight( pText, scale, 0 );

	// ->drawText() is draw from the "bottom up"
	yPos += textHeight;

	// reformat?
	switch( formatting )
	{
	case LEFT_JUSTIFY:
		break;

	case CENTRE_JUSTIFY:
		xPos -= (textWidth/2);
		break;

	case RIGHT_JUSTIFY:
		xPos -= textWidth;
		break;
	}

	// draw
	dc_->drawText( xPos, yPos, scale, colour, pText, hSpacing, numChars, style );
}

void*
UI_Utils::alloc( int size ) 
{
	char	*p; 

	if ( allocPoint_ + size > MEM_POOL_SIZE ) 
	{
		outOfMemory_ = true;
		Common::printf("UI_Alloc: Failure. Out of memory!\n");
		return nullptr;
	}

	p = &memoryPool_[allocPoint_];

	allocPoint_ += ( size + 15 ) & ~15;

	return p;
}

void 
UI_Utils::initMemory() 
{
	allocPoint_ = 0;
	outOfMemory_ = false;
}

int 
UI_Utils::outOfMemory() 
{
	return outOfMemory_;
}

void 
UI_Utils::string_Init() 
{
	int i;
	for( i = 0; i < HASH_TABLE_SIZE; i++ ) 
		strHandle_[i] = nullptr;

	strHandleCount_ = 0;
	strPoolIndex_ = 0;
	menuCount_ = 0;
	openMenuCount_ = 0;
	initMemory();
	//Item_SetupKeywordHash();
	//Menu_SetupKeywordHash();
	//Controls_GetConfig();
	controlUtils_->getConfig();
}

const char*
UI_Utils::string_Alloc( const char *p ) 
{
	int len;
	long hash;
	StringDef *str, *last;
	static const char *staticNULL = "";

	if (p == nullptr) 
		return nullptr;

	if (*p == 0) 
		return staticNULL;

	hash = hashForString(p);

	str = strHandle_[hash];
	while (str) 
	{
		if (strcmp(p, str->str) == 0) 
			return str->str;

		str = str->next;
	}

	len = strlen(p);
	if (len + strPoolIndex_ + 1 < STRING_POOL_SIZE) 
	{
		int ph = strPoolIndex_;
		strcpy(&strPool_[strPoolIndex_], p);
		strPoolIndex_ += len + 1;

		str = strHandle_[hash];
		last = str;
		while (str && str->next) 
		{
			last = str;
			str = str->next;
		}

		str  = reinterpret_cast<StringDef*>(alloc(sizeof(StringDef)));
		if (!str) {
			return nullptr;
		}
		str->next = nullptr;
		str->str = &strPool_[ph];
		if (last) 
			last->next = str;
		else 
			strHandle_[hash] = str;
		
		return &strPool_[ph];
	}
	return nullptr;
}

void 
UI_Utils::string_Report() 
{
	float f;
	Common::printf("Memory/String Pool Info\n");
	Common::printf("----------------\n");
	f = strPoolIndex_;
	f /= STRING_POOL_SIZE;
	f *= 100;
	Common::printf("String Pool is %.1f%% full, %i bytes out of %i used.\n", f, strPoolIndex_, STRING_POOL_SIZE);
	f = allocPoint_;
	f /= MEM_POOL_SIZE;
	f *= 100;
	Common::printf("Memory Pool is %.1f%% full, %i bytes out of %i used.\n", f, allocPoint_, MEM_POOL_SIZE);
}

long 
UI_Utils::hashForString( const char *str ) 
{
	int		i;
	long	hash;
	char	letter;

	hash = 0;
	i = 0;
	while (str[i] != '\0') {
		letter = tolower(str[i]);
		hash+=static_cast<long>(letter)*(i+119);
		i++;
	}
	hash &= (HASH_TABLE_SIZE-1);
	return hash;
}


