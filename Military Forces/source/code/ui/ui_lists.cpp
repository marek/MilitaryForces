#include "ui_utils.h"
#include "ui_itemcapture.h"

namespace
{
	constexpr float BAR_WIDTH = 5;			// width of the scroll bar
	constexpr float BAR_GAP = 4;			// between the list and the scroll bar
	constexpr float BAR_MIN_THUMB = 14;
	constexpr float THUMB_ALPHA = 0.45f;
	constexpr float HAIRLINE = 0.4f;
	constexpr float TEXT_PAD = 7;
	constexpr float CELL_GAP = 3;			// space around a picture in its cell
	constexpr float CAPTION_PAD = 5;		// space above and below a caption
	constexpr int WHEEL_ROWS = 3;			// rows of text that one wheel step scrolls
	constexpr int NO_ELEMENT = -1;

	// layout of a flat list, used for both drawing and mouse input
	struct FlatLayout
	{
		int			count;			// number of elements in the list
		int			columns;		// number of elements side by side
		int			visibleRows;
		int			totalRows;
		int			startRow;		// first visible row
		int			maxStartRow;
		float		cellWidth;
		float		cellHeight;
		rectDef_t	body;			// area of the elements
		bool		hasBar;
		rectDef_t	bar;			// area in which the thumb of the scroll bar moves
		rectDef_t	thumb;
	};
}

static FlatLayout flatLayout( UI_Utils *utils, const itemDef_t *item )
{
	const listBoxDef_t *listPtr = static_cast<listBoxDef_t*>( item->typeData );
	const rectDef_t &r = item->window.rect;
	FlatLayout l = {};

	l.count = utils->dc_->feederCount( item->special );
	l.cellHeight = listPtr->elementHeight > 0 ? listPtr->elementHeight : 1;
	l.visibleRows = static_cast<int>( r.h / l.cellHeight );
	if( l.visibleRows < 1 )
		l.visibleRows = 1;

	const float roomAcross = r.w - BAR_WIDTH - BAR_GAP;
	l.columns = 1;
	if( listPtr->elementStyle == LISTBOX_IMAGE && listPtr->elementWidth > 0 )
	{
		l.columns = static_cast<int>( roomAcross / listPtr->elementWidth );
		if( l.columns < 1 )
			l.columns = 1;
	}

	l.totalRows = ( l.count + l.columns - 1 ) / l.columns;
	l.maxStartRow = l.totalRows > l.visibleRows ? l.totalRows - l.visibleRows : 0;
	l.startRow = listPtr->startPos / l.columns;
	if( l.startRow > l.maxStartRow )
		l.startRow = l.maxStartRow;
	if( l.startRow < 0 )
		l.startRow = 0;

	l.hasBar = l.maxStartRow > 0;
	l.body = r;
	l.body.w = l.hasBar || listPtr->elementStyle == LISTBOX_IMAGE ? roomAcross : r.w;
	l.body.h = l.visibleRows * l.cellHeight;
	l.cellWidth = listPtr->elementStyle == LISTBOX_IMAGE ? listPtr->elementWidth : l.body.w;

	if( l.hasBar )
	{
		l.bar.x = r.x + r.w - BAR_WIDTH;
		l.bar.y = r.y;
		l.bar.w = BAR_WIDTH;
		l.bar.h = r.h;

		l.thumb = l.bar;
		l.thumb.h = l.bar.h * l.visibleRows / l.totalRows;
		if( l.thumb.h < BAR_MIN_THUMB )
			l.thumb.h = BAR_MIN_THUMB;
		l.thumb.y = l.bar.y + ( l.bar.h - l.thumb.h ) * l.startRow / l.maxStartRow;
	}
	return l;
}

static int flatElementAt( UI_Utils *utils, const FlatLayout &l, float x, float y )
{
	if( !utils->rect_ContainsPoint( &l.body, x, y ) )
		return NO_ELEMENT;

	const int column = static_cast<int>( ( x - l.body.x ) / l.cellWidth );
	const int row = static_cast<int>( ( y - l.body.y ) / l.cellHeight );
	if( column >= l.columns || row >= l.visibleRows )
		return NO_ELEMENT;

	const int element = ( l.startRow + row ) * l.columns + column;
	return element < l.count ? element : NO_ELEMENT;
}

static const char *fitText( UI_Utils *utils, const char *text, float scale, float width )
{
	static char fitted[256];
	constexpr char DOTS[] = "...";

	if( utils->dc_->textWidth( text, scale, 0 ) <= width )
		return text;

	int length = strlen( text );
	if( length > static_cast<int>( sizeof( fitted ) - sizeof( DOTS ) ) )
		length = sizeof( fitted ) - sizeof( DOTS );

	for( ; length > 0; length-- )
	{
		memcpy( fitted, text, length );
		strcpy( fitted + length, DOTS );
		if( utils->dc_->textWidth( fitted, scale, 0 ) <= width )
			return fitted;
	}
	return DOTS;
}

static void flatSetStartRow( listBoxDef_t *listPtr, const FlatLayout &l, int row )
{
	if( row > l.maxStartRow )
		row = l.maxStartRow;
	if( row < 0 )
		row = 0;
	listPtr->startPos = row * l.columns;
}

void
UI_Utils::item_FlatList_Paint( itemDef_t *item )
{
	const menuDef_t *menu = static_cast<menuDef_t*>( item->parent );
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>( item->typeData );
	const FlatLayout l = flatLayout( this, item );
	const bool grid = listPtr->elementStyle == LISTBOX_IMAGE;
	qhandle_t optionalImage;

	listPtr->startPos = l.startRow * l.columns;
	listPtr->endPos = listPtr->startPos + l.visibleRows * l.columns;
	if( listPtr->endPos > l.count )
		listPtr->endPos = l.count;

	const int hot = pointerLed_ && !itemCapture_ && !openDropdown_ && ( item->window.flags & WINDOW_MOUSEOVER )
		? flatElementAt( this, l, dc_->cursorX_, dc_->cursorY_ ) : NO_ELEMENT;

	const float captionHeight = grid && item->textscale > 0 ? dc_->textHeight( "X", item->textscale, 0 ) + 2 * CAPTION_PAD : 0;

	for( int element = listPtr->startPos; element < listPtr->endPos; element++ )
	{
		const int place = element - listPtr->startPos;
		rectDef_t cell = { l.body.x + ( place % l.columns ) * l.cellWidth, l.body.y + ( place / l.columns ) * l.cellHeight,
			l.cellWidth, l.cellHeight };
		const bool chosen = !listPtr->notselectable && element == item->cursorPos;

		if( grid )
		{
			rectDef_t frame = { cell.x + CELL_GAP, cell.y + CELL_GAP, cell.w - 2 * CELL_GAP, cell.h - 2 * CELL_GAP };
			rectDef_t caption = { frame.x, frame.y + frame.h - captionHeight, frame.w, captionHeight };

			dc_->fillRect( frame.x, frame.y, frame.w, frame.h, chosen ? menu->controlAccentColor : menu->controlBackColor );

			const qhandle_t image = dc_->feederItemImage( item->special, element );
			if( image )
			{
				dc_->setColor( nullptr );
				dc_->drawHandlePic( frame.x, frame.y, frame.w, frame.h - captionHeight, image );
			}

			if( captionHeight > 0 )
			{
				const char *text = dc_->feederItemText( item->special, element, 0, &optionalImage );
				if( text )
					control_TextCentred( caption, item->textscale, chosen ? menu->controlOnAccentColor : item->window.foreColor,
						fitText( this, text, item->textscale, caption.w - 2 * CAPTION_PAD ), item->textStyle );
			}

			if( chosen || element == hot )
				dc_->drawRect( frame.x, frame.y, frame.w, frame.h, HAIRLINE, chosen ? menu->controlAccentColor : item->window.foreColor );
			else
				dc_->drawRect( frame.x, frame.y, frame.w, frame.h, HAIRLINE, menu->controlLineColor );
			continue;
		}

		if( chosen )
			dc_->fillRect( cell.x, cell.y, cell.w, cell.h, menu->controlAccentColor );
		else if( element == hot )
			dc_->fillRect( cell.x, cell.y, cell.w, cell.h, menu->controlBackColor );

		const float *color = chosen ? menu->controlOnAccentColor : item->window.foreColor;
		const float textY = control_TextY( cell, item->textscale );

		if( listPtr->numColumns <= 0 )
		{
			const char *text = dc_->feederItemText( item->special, element, 0, &optionalImage );
			if( text )
				dc_->drawText( cell.x + TEXT_PAD, textY, item->textscale, color,
					fitText( this, text, item->textscale, cell.w - 2 * TEXT_PAD ), 0, 0, item->textStyle );
			continue;
		}

		for( int j = 0; j < listPtr->numColumns; j++ )
		{
			const columnInfo_t &column = listPtr->columnInfo[j];
			const char *text = dc_->feederItemText( item->special, element, j, &optionalImage );

			if( optionalImage >= 0 )
			{
				dc_->setColor( nullptr );
				dc_->drawHandlePic( cell.x + TEXT_PAD + column.pos, cell.y + ( cell.h - column.width ) * 0.5f,
					column.width, column.width, optionalImage );
			}
			else if( text )
			{
				dc_->drawText( cell.x + TEXT_PAD + column.pos, textY, item->textscale, color, text, 0, column.maxChars, item->textStyle );
			}
		}
	}

	if( l.hasBar )
	{
		dc_->fillRect( l.bar.x, l.bar.y, l.bar.w, l.bar.h, menu->controlBackColor );
		vec4_t thumbColor;
		memcpy( thumbColor, item->window.foreColor, sizeof(vec4_t) );
		thumbColor[3] *= THUMB_ALPHA;
		dc_->fillRect( l.thumb.x, l.thumb.y, l.thumb.w, l.thumb.h, itemCapture_ == item ? menu->controlAccentColor : thumbColor );
	}
}

// part of the scroll bar at a point, as WINDOW_LB_ flags
int
UI_Utils::item_FlatList_OverBar( itemDef_t *item, float x, float y )
{
	const FlatLayout l = flatLayout( this, item );

	if( !l.hasBar || !rect_ContainsPoint( &l.bar, x, y ) )
		return 0;
	if( y < l.thumb.y )
		return WINDOW_LB_PGUP;
	if( y >= l.thumb.y + l.thumb.h )
		return WINDOW_LB_PGDN;
	return WINDOW_LB_THUMB;
}

// moves the thumb with the mouse while it is held
void
UI_Utils::item_FlatList_DragThumb( itemDef_t *item )
{
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>( item->typeData );
	const FlatLayout l = flatLayout( this, item );
	const float travel = l.bar.h - l.thumb.h;

	if( !l.hasBar || travel <= 0 )
		return;

	const float along = ( dc_->cursorY_ - l.bar.y - l.thumb.h * 0.5f ) / travel;
	flatSetStartRow( listPtr, l, static_cast<int>( along * l.maxStartRow + 0.5f ) );
}

// scrolls a flat list with the mouse wheel, returns false if there is nothing to scroll
bool
UI_Utils::item_FlatList_Wheel( itemDef_t *item, int key )
{
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>( item->typeData );
	const FlatLayout l = flatLayout( this, item );

	if( !l.hasBar )
		return false;

	const int rows = listPtr->elementStyle == LISTBOX_IMAGE ? 1 : WHEEL_ROWS;
	flatSetStartRow( listPtr, l, l.startRow + ( key == K_MWHEELDOWN ? rows : -rows ) );
	return true;
}

// Moves the selection to an element, scrolls it into view and tells the feeder.
void
UI_Utils::item_FlatList_Select( itemDef_t *item, int element )
{
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>( item->typeData );
	const FlatLayout l = flatLayout( this, item );

	if( l.count <= 0 )
		return;
	if( element >= l.count )
		element = l.count - 1;
	if( element < 0 )
		element = 0;

	const int row = element / l.columns;
	if( row < l.startRow )
		flatSetStartRow( listPtr, l, row );
	else if( row >= l.startRow + l.visibleRows )
		flatSetStartRow( listPtr, l, row - l.visibleRows + 1 );

	listPtr->cursorPos = element;
	if( item->cursorPos != element )
	{
		item->cursorPos = element;
		dc_->feederSelection( item->special, element );
	}
}

bool
UI_Utils::item_FlatList_HandleKey( itemDef_t *item, int key, bool force )
{
	listBoxDef_t *listPtr = static_cast<listBoxDef_t*>( item->typeData );
	const FlatLayout l = flatLayout( this, item );
	const bool pointerOn = rect_ContainsPoint( &item->window.rect, dc_->cursorX_, dc_->cursorY_ );

	if( key == K_MOUSE1 || key == K_MOUSE2 )
	{
		if( !force && !pointerOn )
			return false;

		const int over = item_FlatList_OverBar( item, dc_->cursorX_, dc_->cursorY_ );
		if( over & WINDOW_LB_PGUP )
			flatSetStartRow( listPtr, l, l.startRow - l.visibleRows );
		else if( over & WINDOW_LB_PGDN )
			flatSetStartRow( listPtr, l, l.startRow + l.visibleRows );
		else if( !over )
		{
			const int element = flatElementAt( this, l, dc_->cursorX_, dc_->cursorY_ );
			if( element == NO_ELEMENT || listPtr->notselectable )
				return false;

			const bool again = dc_->realTime_ < lastListBoxClickTime_ && element == item->cursorPos;
			lastListBoxClickTime_ = dc_->realTime_ + DOUBLE_CLICK_DELAY;
			item_FlatList_Select( item, element );
			if( again && listPtr->doubleClick )
				item_RunScript( item, listPtr->doubleClick );
		}
		return true;
	}

	if( !force && !( item->window.flags & WINDOW_HASFOCUS ) )
		return false;

	int step;
	switch( key )
	{
	case K_UPARROW:		case K_KP_UPARROW:		step = -l.columns; break;
	case K_DOWNARROW:	case K_KP_DOWNARROW:	step = l.columns; break;
	case K_PGUP:		case K_KP_PGUP:			step = -l.visibleRows * l.columns; break;
	case K_PGDN:		case K_KP_PGDN:			step = l.visibleRows * l.columns; break;
	case K_HOME:		case K_KP_HOME:			step = -l.count; break;
	case K_END:			case K_KP_END:			step = l.count; break;
	case K_LEFTARROW:	case K_KP_LEFTARROW:
		if( l.columns < 2 )
			return false;
		step = -1;
		break;
	case K_RIGHTARROW:	case K_KP_RIGHTARROW:
		if( l.columns < 2 )
			return false;
		step = 1;
		break;
	default:
		return false;
	}

	if( listPtr->notselectable )
		flatSetStartRow( listPtr, l, l.startRow + step / l.columns );
	else
		item_FlatList_Select( item, item->cursorPos + step );
	return true;
}
