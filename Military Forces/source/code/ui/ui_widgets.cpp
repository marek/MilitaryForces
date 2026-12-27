#include "ui_utils.h"

#include <algorithm>
#include "ui_controls.h"
#include "ui_precomp.h"

namespace
{
	constexpr float ROW_INSET = 4;			// space above and below a control in its row
	constexpr float HAIRLINE = 0.4f;		// line thickness, about 1 pixel
	constexpr float TEXT_PAD = 7;			// space between a control's edge and its text
	constexpr float SWITCH_KNOB_GAP = 2;
	constexpr float SLIDER_VALUE_WIDTH = 34;	// width kept free for the number beside the slider
	constexpr float SLIDER_BAR_HEIGHT = 3;
	constexpr float SLIDER_THUMB = 7;
	constexpr float SLIDER_KEY_STEPS = 20;	// arrow key presses from one end of the slider to the other
	constexpr float ARROW_LENGTH = 4;		// from the base of an arrow to its tip
	constexpr float SWITCH_MSEC = 120;
	constexpr int DROPDOWN_NONE = -1;
	constexpr float CONTROL_MAX_H = 22;		// a control gets no higher than this, even in a taller row
	constexpr float FAINT_ALPHA = 0.62f;	// alpha of a row's second line, as a fraction of the first line's
	constexpr float DESCRIPTION_SCALE = 0.2084f;	// text scale for letters 10 units high
	constexpr float DESCRIPTION_RISE = 7;	// from the bottom of the row to the description text

	constexpr float COUNTER_ARROW_SHARE = 0.25f;	// width of the click area at each end of a counter, as a fraction of its width
	constexpr int CHAR_BACKSPACE = 'h' - 'a' + 1;	// ctrl-h, the character code of backspace
	constexpr float PERCENT = 100;
	constexpr float DECIMAL_RANGE = 50;	// sliders with a smaller range than this show one decimal

	enum class ArrowDir { LEFT, RIGHT, DOWN };

	const editFieldDef_t &rangeOf( const itemDef_t *item )
	{
		return *static_cast<const editFieldDef_t*>( item->typeData );
	}

	bool isPercentage( const itemDef_t *item )
	{
		return item->controlKind != CONTROL_COUNTER && rangeOf( item ).minVal == 0 && rangeOf( item ).maxVal == 1;
	}

	float numberScale( const itemDef_t *item )
	{
		return isPercentage( item ) ? PERCENT : 1;
	}

	bool hasDecimal( const itemDef_t *item )
	{
		return item->controlKind != CONTROL_COUNTER && !isPercentage( item ) &&
			rangeOf( item ).maxVal - rangeOf( item ).minVal < DECIMAL_RANGE;
	}

	std::string numberText( const itemDef_t *item, float value )
	{
		return hasDecimal( item ) ? va( "%.1f", value ) : va( "%i", static_cast<int>( lroundf( value * numberScale( item ) ) ) );
	}

	bool numberLetter( const itemDef_t *item, int letter )
	{
		return ( letter >= '0' && letter <= '9' ) || ( letter == '.' && hasDecimal( item ) ) ||
			( letter == '-' && rangeOf( item ).minVal < 0 );
	}

	size_t numberLength( const itemDef_t *item )
	{
		constexpr size_t signAndDecimal = 3;
		const size_t digits = strlen( va( "%i", static_cast<int>( rangeOf( item ).maxVal * numberScale( item ) ) ) );
		return item->controlKind == CONTROL_COUNTER ? digits : digits + signAndDecimal;
	}

	const char *typedText( const std::string &number, bool typedOver )
	{
		return va( "%s%s", number.c_str(), typedOver ? "" : "|" );
	}

	bool isClick( int key )
	{
		return key == K_MOUSE1 || key == K_MOUSE2 || key == K_MOUSE3;
	}
}

// The part of the item's rect its control is drawn in.
void
UI_Utils::item_Control_Rect( const itemDef_t *item, rectDef_t *r )
{
	const rectDef_t &row = item->window.rect;

	r->w = item->controlWidth < row.w ? item->controlWidth : row.w;
	r->x = row.x + row.w - r->w;
	r->h = row.h - 2 * ROW_INSET;
	if( r->h > CONTROL_MAX_H )
		r->h = CONTROL_MAX_H;
	r->y = row.y + ( row.h - r->h ) * 0.5f;
}

// The y that text is drawn at to sit in the middle of a rect.
float
UI_Utils::control_TextY( const rectDef_t &r, float scale )
{
	return r.y + ( r.h + dc_->textHeight( "X", scale, 0 ) ) * 0.5f;
}

void
UI_Utils::control_TextCentred( const rectDef_t &r, float scale, const vec4_t color, const char *text, int style )
{
	const float x = r.x + ( r.w - dc_->textWidth( text, scale, 0 ) ) * 0.5f;
	dc_->drawText( x, control_TextY( r, scale ), scale, color, text, 0, 0, style );
}

static void drawArrow( UI_DisplayContext *dc, float cx, float cy, ArrowDir dir, const vec4_t color )
{
	const float pixel = dc->spaceScale_ > 0 ? 1 / dc->spaceScale_ : 1;
	const int rows = std::max( 2, static_cast<int>( ARROW_LENGTH / pixel + 0.5f ) );

	for( int i = 0; i < rows; i++ )
	{
		const float half = ( rows - i ) * pixel;
		const float along = ( i - rows * 0.5f ) * pixel;

		if( dir == ArrowDir::DOWN )
			dc->fillRect( cx - half, cy + along, 2 * half, pixel, color );
		else if( dir == ArrowDir::RIGHT )
			dc->fillRect( cx + along, cy - half, pixel, 2 * half, color );
		else
			dc->fillRect( cx - along - pixel, cy - half, pixel, 2 * half, color );
	}
}

void
UI_Utils::control_Frame( const rectDef_t &r, const menuDef_t *menu, bool lit )
{
	dc_->fillRect( r.x, r.y, r.w, r.h, menu->controlBackColor );
	dc_->drawRect( r.x, r.y, r.w, r.h, HAIRLINE, lit ? menu->controlAccentColor : menu->controlLineColor );
}

void
UI_Utils::item_Switch_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	const bool on = item->cvar && dc_->getCVarValue( item->cvar ) != 0;
	rectDef_t r, track;

	if( item->text )
		item_Text_Paint( item );
	item_Control_Rect( item, &r );

	const float step = dc_->frameTime_ / SWITCH_MSEC;
	item->controlAmount += on ? step : -step;
	if( item->controlAmount < 0 )
		item->controlAmount = 0;
	else if( item->controlAmount > 1 )
		item->controlAmount = 1;

	track.h = r.h;
	track.w = 2 * r.h;
	track.x = r.x + r.w - track.w;
	track.y = r.y;

	vec4_t fill, knob;
	lerpColor( menu->controlBackColor, menu->controlAccentColor, fill, item->controlAmount );
	lerpColor( item->window.foreColor, menu->controlOnAccentColor, knob, item->controlAmount );

	dc_->fillRect( track.x, track.y, track.w, track.h, fill );
	dc_->drawRect( track.x, track.y, track.w, track.h, HAIRLINE, on ? menu->controlAccentColor : menu->controlLineColor );

	const float knobSize = track.h - 2 * SWITCH_KNOB_GAP;
	const float travel = track.w - knobSize - 2 * SWITCH_KNOB_GAP;
	dc_->fillRect( track.x + SWITCH_KNOB_GAP + travel * item->controlAmount, track.y + SWITCH_KNOB_GAP, knobSize, knobSize, knob );
}

bool
UI_Utils::item_Switch_HandleKey( itemDef_t *item, int key )
{
	if( !item->cvar || !( item->window.flags & WINDOW_HASFOCUS ) )
		return false;

	if( isClick( key ) && !rect_ContainsPoint( &item->window.rect, dc_->cursorX_, dc_->cursorY_ ) )
		return false;

	if( isClick( key ) || key == K_ENTER || key == K_KP_ENTER || key == K_LEFTARROW || key == K_RIGHTARROW )
	{
		dc_->setCVar( item->cvar, va( "%i", !dc_->getCVarValue( item->cvar ) ) );
		return true;
	}
	return false;
}

void
UI_Utils::item_Multi_SetIndex( itemDef_t *item, int index )
{
	multiDef_t *multiPtr = static_cast<multiDef_t*>( item->typeData );
	if( !multiPtr || multiPtr->count <= 0 || !item->cvar )
		return;

	index = ( index % multiPtr->count + multiPtr->count ) % multiPtr->count;

	if( multiPtr->strDef )
	{
		dc_->setCVar( item->cvar, multiPtr->cvarStr[index] );
		return;
	}

	const float value = multiPtr->cvarValue[index];
	if( static_cast<float>( static_cast<int>( value ) ) == value )
		dc_->setCVar( item->cvar, va( "%i", static_cast<int>( value ) ) );
	else
		dc_->setCVar( item->cvar, va( "%f", value ) );
}

void
UI_Utils::item_Segmented_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	const multiDef_t *multiPtr = static_cast<multiDef_t*>( item->typeData );
	rectDef_t r;

	if( item->text )
		item_Text_Paint( item );
	if( !multiPtr || multiPtr->count <= 0 )
		return;

	item_Control_Rect( item, &r );
	control_Frame( r, menu, false );

	const int current = item_Multi_Current( item );
	const float cellWidth = r.w / multiPtr->count;

	for( int i = 0; i < multiPtr->count; i++ )
	{
		rectDef_t cell = { r.x + i * cellWidth, r.y, cellWidth, r.h };

		if( i == current )
			dc_->fillRect( cell.x, cell.y, cell.w, cell.h, menu->controlAccentColor );
		else if( i > 0 && ( current < 0 || i != current + 1 ) )
			dc_->fillRect( cell.x, cell.y, HAIRLINE, cell.h, menu->controlLineColor );

		control_TextCentred( cell, item->textscale, i == current ? menu->controlOnAccentColor : item->window.foreColor,
			multiPtr->cvarList[i], item->textStyle );
	}
}

void
UI_Utils::item_Stepper_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	rectDef_t r;

	if( item->text )
		item_Text_Paint( item );

	item_Control_Rect( item, &r );
	control_Frame( r, menu, false );

	const float mid = r.y + r.h * 0.5f;
	drawArrow( dc_.get(), r.x + r.h * 0.5f, mid, ArrowDir::LEFT, item->window.foreColor );
	drawArrow( dc_.get(), r.x + r.w - r.h * 0.5f, mid, ArrowDir::RIGHT, item->window.foreColor );
	control_TextCentred( r, item->textscale, item->window.foreColor, item_Multi_Setting( item ), item->textStyle );
}

void
UI_Utils::item_Dropdown_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	rectDef_t r;

	if( item->text )
		item_Text_Paint( item );

	item_Control_Rect( item, &r );
	control_Frame( r, menu, openDropdown_ == item );

	dc_->drawText( r.x + TEXT_PAD, control_TextY( r, item->textscale ), item->textscale, item->window.foreColor,
		item_Multi_Setting( item ), 0, 0, item->textStyle );
	drawArrow( dc_.get(), r.x + r.w - r.h * 0.5f, r.y + r.h * 0.5f, ArrowDir::DOWN, item->window.foreColor );
}

// Where the open drop-down's list is: under its control, or over it when there is no room under.
void
UI_Utils::item_Dropdown_ListRect( const itemDef_t *item, rectDef_t *list )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	const multiDef_t *multiPtr = static_cast<multiDef_t*>( item->typeData );
	rectDef_t r;

	item_Control_Rect( item, &r );

	list->x = r.x;
	list->w = r.w;
	list->h = r.h * ( multiPtr ? multiPtr->count : 0 );
	list->y = r.y + r.h;
	const float bottom = menu->window.rect.y + menu->window.rect.h;
	if( list->y + list->h > bottom )
	{
		list->y = r.y - list->h >= menu->window.rect.y ? r.y - list->h : bottom - list->h;
	}
}

// The row of the open list the pointer is on, or DROPDOWN_NONE.
int
UI_Utils::item_Dropdown_RowAtPointer( const itemDef_t *item )
{
	const multiDef_t *multiPtr = static_cast<multiDef_t*>( item->typeData );
	rectDef_t list;

	item_Dropdown_ListRect( item, &list );
	if( !multiPtr || multiPtr->count <= 0 || !rect_ContainsPoint( &list, dc_->cursorX_, dc_->cursorY_ ) )
		return DROPDOWN_NONE;

	const int row = static_cast<int>( ( dc_->cursorY_ - list.y ) / ( list.h / multiPtr->count ) );
	return row < multiPtr->count ? row : multiPtr->count - 1;
}

// Drawn after everything else in the menu, so the list lies over the rows under it.
void
UI_Utils::item_Dropdown_PaintList( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	const multiDef_t *multiPtr = static_cast<multiDef_t*>( item->typeData );
	rectDef_t list;

	if( !multiPtr || multiPtr->count <= 0 )
		return;

	item_Dropdown_ListRect( item, &list );

	vec4_t solid;
	memcpy( solid, menu->controlBackColor, sizeof(vec4_t) );
	solid[3] = 1;
	dc_->fillRect( list.x, list.y, list.w, list.h, solid );

	const int current = item_Multi_FindCvarByValue( item );
	const int hot = item_Dropdown_RowAtPointer( item );
	const float rowHeight = list.h / multiPtr->count;

	for( int i = 0; i < multiPtr->count; i++ )
	{
		rectDef_t row = { list.x, list.y + i * rowHeight, list.w, rowHeight };
		const bool lit = i == hot;

		if( lit )
			dc_->fillRect( row.x, row.y, row.w, row.h, menu->controlAccentColor );
		dc_->drawText( row.x + TEXT_PAD, control_TextY( row, item->textscale ), item->textscale,
			lit ? menu->controlOnAccentColor : ( i == current ? menu->controlAccentColor : item->window.foreColor ),
			multiPtr->cvarList[i], 0, 0, item->textStyle );
	}

	dc_->drawRect( list.x, list.y, list.w, list.h, HAIRLINE, menu->controlAccentColor );
}

// A key or click while a drop-down is open: a click on a row picks it, anything else shuts the list.
// Returns true when the key was used.
bool
UI_Utils::dropdown_HandleKey( menuDef_t *menu, int key )
{
	itemDef_t *item = openDropdown_;

	if( !item )
		return false;

	openDropdown_ = nullptr;
	if( item->parent != menu )
		return false;

	if( key == K_MOUSE1 )
	{
		const int row = item_Dropdown_RowAtPointer( item );
		if( row != DROPDOWN_NONE )
		{
			item_Multi_SetIndex( item, row );
			item_Action( item );
		}
	}
	return true;
}

bool
UI_Utils::item_Choice_HandleKey( itemDef_t *item, int key )
{
	const multiDef_t *multiPtr = static_cast<multiDef_t*>( item->typeData );

	if( !multiPtr || multiPtr->count <= 0 || !item->cvar || !( item->window.flags & WINDOW_HASFOCUS ) )
		return false;

	const int current = item_Multi_FindCvarByValue( item );

	if( key == K_LEFTARROW || key == K_RIGHTARROW )
	{
		item_Multi_SetIndex( item, current + ( key == K_RIGHTARROW ? 1 : -1 ) );
		return true;
	}

	if( key == K_ENTER || key == K_KP_ENTER )
	{
		if( item->controlKind == CONTROL_DROPDOWN )
		{
			openDropdown_ = item;
			return false;
		}
		item_Multi_SetIndex( item, current + 1 );
		return true;
	}

	if( !isClick( key ) )
		return false;

	rectDef_t r;
	item_Control_Rect( item, &r );
	if( !rect_ContainsPoint( &r, dc_->cursorX_, dc_->cursorY_ ) )
		return false;

	switch( item->controlKind )
	{
	case CONTROL_SEGMENTED:
		{
			int cell = static_cast<int>( ( dc_->cursorX_ - r.x ) / ( r.w / multiPtr->count ) );
			if( cell >= multiPtr->count )
				cell = multiPtr->count - 1;
			if( cell == current )
				return false;
			item_Multi_SetIndex( item, cell );
			return true;
		}
	case CONTROL_DROPDOWN:
		openDropdown_ = item;
		return false;
	default:
		item_Multi_SetIndex( item, current + ( dc_->cursorX_ < r.x + r.w / 3 ? -1 : 1 ) );
		return true;
	}
}

// Where the slider's travel starts and how long it is.
void
UI_Utils::item_Slider_Track( const itemDef_t *item, float *x, float *width )
{
	if( item->controlWidth > 0 )
	{
		rectDef_t r;
		item_Control_Rect( item, &r );
		*x = r.x + SLIDER_THUMB * 0.5f;
		*width = r.w - SLIDER_VALUE_WIDTH - SLIDER_THUMB;
		return;
	}

	*x = item->text ? item->textRect.x + item->textRect.w + 8 : item->window.rect.x;
	*width = SLIDER_WIDTH;
}

void
UI_Utils::item_SliderBar_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	const editFieldDef_t *editDef = static_cast<editFieldDef_t*>( item->typeData );
	rectDef_t r;
	float x, width;

	if( item->controlKind == CONTROL_COUNTER )
	{
		item_Counter_Paint( item );
		return;
	}

	// a progress bar
	if( item->window.flags & WINDOW_DECORATION )
	{
		const rectDef_t &bar = item->window.rect;
		dc_->fillRect( bar.x, bar.y, bar.w, bar.h, menu->controlLineColor );
		if( editDef && item->cvar )
		{
			const float part = ( dc_->getCVarValue( item->cvar ) - editDef->minVal ) / ( editDef->maxVal - editDef->minVal );
			dc_->fillRect( bar.x, bar.y, bar.w * std::clamp( part, 0.0f, 1.0f ), bar.h, item->window.foreColor );
		}
		return;
	}

	if( item->text )
		item_Text_Paint( item );

	item_Control_Rect( item, &r );
	item_Slider_Track( item, &x, &width );

	const float thumb = item_Slider_ThumbPosition( item );
	const float barY = r.y + ( r.h - SLIDER_BAR_HEIGHT ) * 0.5f;

	dc_->fillRect( x, barY, width, SLIDER_BAR_HEIGHT, menu->controlLineColor );
	dc_->fillRect( x, barY, thumb - x, SLIDER_BAR_HEIGHT, menu->controlAccentColor );
	dc_->fillRect( thumb - SLIDER_THUMB * 0.5f, r.y, SLIDER_THUMB, r.h,
		itemCapture_ == item ? menu->controlAccentColor : item->window.foreColor );

	if( !editDef || !item->cvar )
		return;

	const bool typing = typedItem_ == item;
	const char *text;
	if( typing )
		text = typedText( typedNumber_, typedOver_ );
	else
		text = va( isPercentage( item ) ? "%s%%" : "%s", numberText( item, dc_->getCVarValue( item->cvar ) ).c_str() );

	dc_->drawText( r.x + r.w - dc_->textWidth( text, item->textscale, 0 ), control_TextY( r, item->textscale ),
		item->textscale, typing && typedOver_ ? menu->controlAccentColor : item->window.foreColor, text, 0, 0, item->textStyle );
}

// Where the number beside a slider's track is.
void
UI_Utils::item_Slider_NumberRect( const itemDef_t *item, rectDef_t *r )
{
	item_Control_Rect( item, r );
	r->x += r->w - SLIDER_VALUE_WIDTH;
	r->w = SLIDER_VALUE_WIDTH;
}

// Moves a slider by one step when an arrow key is pressed.
bool
UI_Utils::item_SliderBar_HandleArrow( itemDef_t *item, int key )
{
	const editFieldDef_t *editDef = static_cast<editFieldDef_t*>( item->typeData );

	if( !editDef || !item->cvar || !( item->window.flags & WINDOW_HASFOCUS ) )
		return false;

	float value = dc_->getCVarValue( item->cvar ) +
		( key == K_RIGHTARROW ? 1 : -1 ) * ( editDef->maxVal - editDef->minVal ) / SLIDER_KEY_STEPS;
	if( value < editDef->minVal )
		value = editDef->minVal;
	else if( value > editDef->maxVal )
		value = editDef->maxVal;

	dc_->setCVar( item->cvar, va( "%f", value ) );
	return true;
}

void
UI_Utils::item_TextBox_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	const editFieldDef_t *editPtr = static_cast<editFieldDef_t*>( item->typeData );
	const bool editing = editingField_ && editItem_ == item;
	char buff[1024];
	rectDef_t r;

	if( item->text )
		item_Text_Paint( item );

	buff[0] = '\0';
	if( item->cvar )
		dc_->getCVarString( item->cvar, buff, sizeof(buff) );

	item_Control_Rect( item, &r );
	control_Frame( r, menu, editing );

	const int offset = editPtr ? editPtr->paintOffset : 0;
	const int maxChars = editPtr ? editPtr->maxPaintChars : 0;
	const float y = control_TextY( r, item->textscale );

	if( editing )
	{
		const char cursor = dc_->getOverstrikeMode() ? '_' : '|';
		dc_->drawTextWithCursor( r.x + TEXT_PAD, y, item->textscale, item->window.foreColor, buff + offset,
			item->cursorPos - offset, cursor, maxChars, item->textStyle );
	}
	else
	{
		dc_->drawText( r.x + TEXT_PAD, y, item->textscale, item->window.foreColor, buff + offset, 0, maxChars, item->textStyle );
	}
}

void
UI_Utils::number_Set( itemDef_t *item, float value )
{
	const editFieldDef_t *editDef = static_cast<editFieldDef_t*>( item->typeData );

	dc_->setCVar( item->cvar, va( "%.7g", std::clamp( value, editDef->minVal, editDef->maxVal ) ) );
}

// The old number stays until the first key press, which replaces it.
void
UI_Utils::number_StartTyping( itemDef_t *item )
{
	typedItem_ = item;
	typedNumber_ = numberText( item, dc_->getCVarValue( item->cvar ) );
	typedOver_ = true;
}

void
UI_Utils::number_EndTyping( bool keep )
{
	itemDef_t *item = typedItem_;

	typedItem_ = nullptr;
	if( !keep || typedOver_ || typedNumber_.empty() )
		return;
	number_Set( item, static_cast<float>( atof( typedNumber_.c_str() ) ) / numberScale( item ) );
	item_Action( item );
}

// returns true when the key was used
bool
UI_Utils::number_TypeKey( int key )
{
	if( !typedItem_ )
		return false;

	if( key & K_CHAR_FLAG )
	{
		const int letter = key & ~K_CHAR_FLAG;
		if( letter == CHAR_BACKSPACE )
		{
			if( !typedNumber_.empty() )
				typedNumber_.pop_back();
			typedOver_ = false;
		}
		else if( numberLetter( typedItem_, letter ) )
		{
			if( typedOver_ )
				typedNumber_.clear();
			typedOver_ = false;
			const bool again = letter == '.' && typedNumber_.find( '.' ) != std::string::npos;
			const bool late = letter == '-' && !typedNumber_.empty();
			if( typedNumber_.size() < numberLength( typedItem_ ) && !again && !late )
				typedNumber_ += static_cast<char>( letter );
		}
		return true;
	}

	switch( key )
	{
	case K_ESCAPE:
		number_EndTyping( false );
		return true;
	case K_ENTER:
	case K_KP_ENTER:
		number_EndTyping( true );
		return true;
	case K_TAB:
	case K_UPARROW:
	case K_DOWNARROW:
	case K_LEFTARROW:
	case K_RIGHTARROW:
	case K_MOUSE1:
	case K_MOUSE2:
	case K_MOUSE3:
		number_EndTyping( true );
		return false;
	case K_MWHEELUP:
	case K_MWHEELDOWN:
		return false;
	default:
		return true;
	}
}

// Typing starts with a click on the number, Enter, or the number's first letter.
bool
UI_Utils::number_AskedToType( itemDef_t *item, int key, const rectDef_t &number )
{
	if( !item->typeData || !item->cvar || !( item->window.flags & WINDOW_HASFOCUS ) )
		return false;

	const bool letter = ( key & K_CHAR_FLAG ) && numberLetter( item, key & ~K_CHAR_FLAG );
	const bool click = isClick( key ) && rect_ContainsPoint( &number, dc_->cursorX_, dc_->cursorY_ );
	if( !letter && !click && key != K_ENTER && key != K_KP_ENTER )
		return false;

	number_StartTyping( item );
	if( letter )
		number_TypeKey( key );
	return true;
}

void
UI_Utils::item_Counter_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	rectDef_t r;

	if( item->text )
		item_Text_Paint( item );

	const bool typing = typedItem_ == item;
	item_Control_Rect( item, &r );
	control_Frame( r, menu, typing );

	const float mid = r.y + r.h * 0.5f;
	drawArrow( dc_.get(), r.x + r.h * 0.5f, mid, ArrowDir::LEFT, item->window.foreColor );
	drawArrow( dc_.get(), r.x + r.w - r.h * 0.5f, mid, ArrowDir::RIGHT, item->window.foreColor );

	if( typing )
	{
		control_TextCentred( r, item->textscale, typedOver_ ? menu->controlAccentColor : item->window.foreColor,
			typedText( typedNumber_, typedOver_ ), item->textStyle );
		return;
	}

	const int value = item->cvar ? static_cast<int>( dc_->getCVarValue( item->cvar ) ) : 0;
	control_TextCentred( r, item->textscale, item->window.foreColor,
		value == 0 && item->zeroText ? item->zeroText : va( "%i", value ), item->textStyle );
}

bool
UI_Utils::item_Counter_HandleKey( itemDef_t *item, int key )
{
	rectDef_t r;

	if( !item->typeData || !item->cvar || !( item->window.flags & WINDOW_HASFOCUS ) )
		return false;

	item_Control_Rect( item, &r );

	const float arrow = r.w * COUNTER_ARROW_SHARE;
	const rectDef_t number = { r.x + arrow, r.y, r.w - 2 * arrow, r.h };
	if( number_AskedToType( item, key, number ) )
		return false;

	int way;
	if( key == K_LEFTARROW )
		way = -1;
	else if( key == K_RIGHTARROW )
		way = 1;
	else if( isClick( key ) && rect_ContainsPoint( &r, dc_->cursorX_, dc_->cursorY_ ) )
		way = dc_->cursorX_ < number.x ? -1 : 1;
	else
		return false;

	const float step = item->controlStep > 0 ? item->controlStep : 1;
	const float now = dc_->getCVarValue( item->cvar ) / step;
	number_Set( item, ( way > 0 ? floorf( now ) + 1 : ceilf( now ) - 1 ) * step );
	return true;
}

void
UI_Utils::item_BindRow_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	const bool assigning = waitingForKey_ && bindItem_ == item;
	rectDef_t r;

	// a key that is held long enough is bound as a long press
	if( assigning && pendingBindKey_ != -1 && dc_->realTime_ - pendingBindTime_ >= ControlUtils::holdTime )
		item_Bind_Assign( item, pendingBindKey_, true );

	if( item->text )
		item_Text_Paint( item );

	item_Control_Rect( item, &r );
	control_Frame( r, menu, assigning );
	controlUtils_->bindingFromName( item->cvar );
	control_TextCentred( r, item->textscale, assigning ? menu->controlAccentColor : item->window.foreColor,
		assigning ? "Tap a key, or hold it for long press" : controlUtils_->nameBind1_, item->textStyle );
}

// Draws the faint second line of a row and the thin line at its bottom.
void
UI_Utils::item_Row_PaintExtras( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	const rectDef_t &r = item->window.rect;

	if( item->description )
	{
		vec4_t faint;
		memcpy( faint, item->window.foreColor, sizeof(vec4_t) );
		faint[3] *= FAINT_ALPHA;
		dc_->boldText_ = false;
		dc_->drawText( r.x + item->textalignx, r.y + r.h - DESCRIPTION_RISE, DESCRIPTION_SCALE, faint, item->description, 0, 0, 0 );
	}
	if( item->rowLine )
		dc_->fillRect( r.x, r.y + r.h - HAIRLINE, r.w, HAIRLINE, menu->controlLineColor );
}

// Whether the item is the selected tab: its cvar has the tab's value.
bool
UI_Utils::item_TabChosen( const itemDef_t *item )
{
	if( !item->tabCvar || !item->tabValue )
		return false;

	char value[MAX_CVAR_VALUE_STRING];
	dc_->getCVarString( item->tabCvar, value, sizeof(value) );
	return Q_stricmp( value, item->tabValue ) == 0;
}

// Whether the item opens the menu it is in.
bool
UI_Utils::item_OpensOwnMenu( const itemDef_t *item )
{
	const menuDef_t *menu = static_cast<const menuDef_t*>( item->parent );
	return item->opens && menu->window.name && Q_stricmp( menu->window.name, item->opens ) == 0;
}

// fontFamily "file" { size size ... }: one font at several heights, in units of the 480-line layout
bool
UI_Utils::pc_FontFamily_Parse( int handle, fontFamily_t *family )
{
	UI_PrecompilerTools::PC_Token token;
	const char *file;

	if( !pc_String_Parse( handle, &file ) || !getPrecompilerTools()->readTokenHandle( handle, &token ) || token.string_[0] != '{' )
		return false;

	family->count = 0;
	while( getPrecompilerTools()->readTokenHandle( handle, &token ) )
	{
		if( token.string_[0] == '}' )
			return true;

		const int size = atoi( token.string_ );
		if( size <= 0 || family->count >= MAX_FONT_FAMILY_SIZES || ( family->count > 0 && size <= family->sizes[family->count - 1] ) )
		{
			pc_SourceError( handle, "a font family takes up to %d sizes, smallest first", MAX_FONT_FAMILY_SIZES );
			return false;
		}
		dc_->registerFont( file, size, &family->fonts[family->count] );
		family->sizes[family->count++] = size;
	}
	return false;
}
