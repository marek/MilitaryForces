#include "ui_utils.h"

namespace
{
	constexpr float BAR_WIDTH = 5;
	constexpr float BAR_GAP = 6;			// space between the children and the scroll bar
	constexpr float BAR_MIN_THUMB = 14;
	constexpr float THUMB_ALPHA = 0.45f;
	constexpr int WHEEL_CHILDREN = 2;		// children scrolled by one notch of the mouse wheel
	constexpr int PAGE_CHILDREN = 5;		// children scrolled by a click above or below the thumb
}

// A child that is hidden takes no room.
bool
UI_Utils::layout_TakesRoom( itemDef_t *item )
{
	if( !( item->window.flags & WINDOW_VISIBLE ) )
		return false;
	if( ( item->cvarFlags & ( CVAR_SHOW | CVAR_HIDE ) ) && !item_EnableShowViaCvar( item, CVAR_SHOW ) )
		return false;
	return true;
}

// Whether a container the item is in, at any depth, is hidden.
bool
UI_Utils::layout_InHidden( itemDef_t *item )
{
	for( itemDef_t *container = item->container; container; container = container->container )
	{
		if( !layout_TakesRoom( container ) )
			return true;
	}
	return false;
}

static bool isInside( const itemDef_t *item, const itemDef_t *container )
{
	for( ; item; item = item->container )
	{
		if( item == container )
			return true;
	}
	return false;
}

// The children of a container that take room, in the order they are written.
int
UI_Utils::layout_Children( menuDef_t *menu, itemDef_t *container, itemDef_t **children )
{
	int count = 0;

	for( int i = 0; i < menu->itemCount; i++ )
	{
		itemDef_t *item = menu->items[i];
		if( item->container == container && layout_TakesRoom( item ) )
			children[count++] = item;
	}
	return count;
}

// The height an item asks for: the one written for it, or for a container with none written, what
// its children need.
float
UI_Utils::layout_Height( menuDef_t *menu, itemDef_t *item )
{
	if( item->layoutKind == LAYOUT_NONE || item->window.rectClient.h > 0 )
		return item->window.rectClient.h;

	itemDef_t *children[MAX_MENUITEMS];
	const int count = layout_Children( menu, item, children );
	float height = 0;

	for( int i = 0; i < count; i++ )
	{
		const float childHeight = layout_Height( menu, children[i] );
		if( item->layoutKind == LAYOUT_ROW )
			height = childHeight > height ? childHeight : height;
		else
			height += childHeight + ( i > 0 ? item->layoutGap : 0 );
	}
	return height + 2 * item->layoutPad;
}

// hidden items get no size, so no clicks
void
UI_Utils::layout_Place( menuDef_t *menu, itemDef_t *item, float x, float y, float w, float h, bool clipped )
{
	rectDef_t &r = item->window.rect;

	if( clipped )
		w = h = 0;

	if( r.x != x || r.y != y || r.w != w || r.h != h )
	{
		r.x = x;
		r.y = y;
		r.w = w;
		r.h = h;

		// makes the position of the text be worked out again
		item->textRect.w = 0;
		item->textRect.h = 0;
	}

	item->clipped = clipped;
	if( item->layoutKind != LAYOUT_NONE )
		layout_Container( menu, item );
}

void
UI_Utils::layout_Container( menuDef_t *menu, itemDef_t *container )
{
	itemDef_t *children[MAX_MENUITEMS];
	const int count = layout_Children( menu, container, children );
	const rectDef_t &r = container->window.rect;
	const rectDef_t inner = { r.x + container->layoutPad, r.y + container->layoutPad,
		r.w - 2 * container->layoutPad, r.h - 2 * container->layoutPad };

	container->layoutHasBar = false;

	if( container->layoutKind == LAYOUT_ROW )
	{
		float fixed = 0;
		int sharing = 0;
		for( int i = 0; i < count; i++ )
		{
			if( children[i]->window.rectClient.w > 0 )
				fixed += children[i]->window.rectClient.w;
			else
				sharing++;
		}

		const float gaps = count > 1 ? ( count - 1 ) * container->layoutGap : 0;
		const float share = sharing > 0 ? ( inner.w - fixed - gaps ) / sharing : 0;
		float x = inner.x;

		for( int i = 0; i < count; i++ )
		{
			const float w = children[i]->window.rectClient.w > 0 ? children[i]->window.rectClient.w : share;
			layout_Place( menu, children[i], x, inner.y, w, inner.h, container->clipped );
			x += w + container->layoutGap;
		}
		return;
	}

	float heights[MAX_MENUITEMS];
	float total = 0;
	for( int i = 0; i < count; i++ )
	{
		heights[i] = layout_Height( menu, children[i] );
		total += heights[i] + ( i > 0 ? container->layoutGap : 0 );
	}

	int first = 0;
	float width = inner.w;

	if( container->layoutScroll && !container->clipped && total > inner.h && count > 0 )
	{
		int maxFirst = count - 1;
		float tail = heights[maxFirst];
		while( maxFirst > 0 && tail + container->layoutGap + heights[maxFirst - 1] <= inner.h )
		{
			maxFirst--;
			tail += container->layoutGap + heights[maxFirst];
		}

		first = container->scrollFirst;

		auto lastInView = [&]( int from )
		{
			float used = heights[from];
			int last = from;
			while( last + 1 < count && used + container->layoutGap + heights[last + 1] <= inner.h )
			{
				last++;
				used += container->layoutGap + heights[last];
			}
			return last;
		};

		if( frameDrag_ == container && container->layoutBar.h > container->layoutThumb.h )
		{
			const float along = ( dc_->cursorY_ - container->layoutBar.y - container->layoutThumb.h * 0.5f ) /
				( container->layoutBar.h - container->layoutThumb.h );
			first = static_cast<int>( along * maxFirst + 0.5f );
		}
		else if( !pointerLed_ )
		{
			for( int i = 0; i < count; i++ )
			{
				itemDef_t *focus = menu_GetFocusedItem( menu );
				if( !focus || !isInside( focus, children[i] ) )
					continue;
				if( i < first )
					first = i;
				while( first < maxFirst && lastInView( first ) < i )
					first++;
				break;
			}
		}

		if( first > maxFirst )
			first = maxFirst;
		if( first < 0 )
			first = 0;
		container->scrollFirst = first;
		container->scrollMax = maxFirst;

		width = inner.w - BAR_WIDTH - BAR_GAP;
		container->layoutHasBar = true;
		container->layoutBar = { inner.x + inner.w - BAR_WIDTH, inner.y, BAR_WIDTH, inner.h };

		float inView = 0;
		for( int i = first; i <= lastInView( first ); i++ )
			inView += heights[i];

		container->layoutThumb = container->layoutBar;
		container->layoutThumb.h = inner.h * inView / total;
		if( container->layoutThumb.h < BAR_MIN_THUMB )
			container->layoutThumb.h = BAR_MIN_THUMB;
		container->layoutThumb.y = inner.y + ( inner.h - container->layoutThumb.h ) * first / ( maxFirst > 0 ? maxFirst : 1 );
	}
	else
	{
		container->scrollFirst = 0;
		container->scrollMax = 0;
	}

	float y = inner.y;
	bool full = false;

	for( int i = 0; i < count; i++ )
	{
		if( container->layoutHasBar && !full && i >= first && y + heights[i] > inner.y + inner.h + 0.01f )
			full = true;

		const bool clipped = container->clipped || i < first || full;
		layout_Place( menu, children[i], inner.x, y, width, heights[i], clipped );
		if( !clipped )
			y += heights[i] + container->layoutGap;
	}
}

// call before painting
void
UI_Utils::menu_Layout( menuDef_t *menu )
{
	if( !menu->hasLayout )
		return;

	for( int i = 0; i < menu->itemCount; i++ )
	{
		itemDef_t *item = menu->items[i];
		if( !item->containerName || item->container )
			continue;

		// a tab and its page can have the same name
		for( int j = 0; j < menu->itemCount && !item->container; j++ )
		{
			itemDef_t *other = menu->items[j];
			if( other->layoutKind != LAYOUT_NONE && other->window.name && !Q_stricmp( other->window.name, item->containerName ) )
				item->container = other;
		}
		if( !item->container || isInside( item->container, item ) )
		{
			Common::printf( "WARNING: menu %s: item %s is in \"%s\", which is not a container of that menu\n",
				menu->window.name ? menu->window.name : "?", item->window.name ? item->window.name : "?", item->containerName );
			item->container = nullptr;
			item->containerName = nullptr;
		}
	}

	for( int i = 0; i < menu->itemCount; i++ )
	{
		itemDef_t *item = menu->items[i];
		if( item->layoutKind != LAYOUT_NONE && !item->container )
		{
			item->clipped = false;
			layout_Container( menu, item );
		}
	}

	for( int i = 0; i < menu->itemCount; i++ )
	{
		itemDef_t *item = menu->items[i];
		if( item->container && layout_InHidden( item ) )
			layout_Place( menu, item, 0, 0, 0, 0, true );
	}
}

// The scroll bars of a menu's frames, drawn over what the frames hold.
void
UI_Utils::menu_PaintFrameBars( menuDef_t *menu )
{
	if( !menu->hasLayout )
		return;

	for( int i = 0; i < menu->itemCount; i++ )
	{
		const itemDef_t *item = menu->items[i];
		if( !item->layoutHasBar || item->clipped || !layout_TakesRoom( menu->items[i] ) )
			continue;

		vec4_t thumbColor;
		memcpy( thumbColor, item->window.foreColor, sizeof(vec4_t) );
		thumbColor[3] *= THUMB_ALPHA;

		dc_->fillRect( item->layoutBar.x, item->layoutBar.y, item->layoutBar.w, item->layoutBar.h, menu->controlBackColor );
		dc_->fillRect( item->layoutThumb.x, item->layoutThumb.y, item->layoutThumb.w, item->layoutThumb.h,
			frameDrag_ == item ? menu->controlAccentColor : thumbColor );
	}
}

// The innermost frame with a scroll bar that the pointer is in, or nullptr.
itemDef_t*
UI_Utils::menu_FrameAtPointer( menuDef_t *menu, bool onBar )
{
	if( !menu->hasLayout )
		return nullptr;

	for( int i = menu->itemCount - 1; i >= 0; i-- )
	{
		itemDef_t *item = menu->items[i];
		if( !item->layoutHasBar || item->clipped || !layout_TakesRoom( item ) )
			continue;
		if( rect_ContainsPoint( onBar ? &item->layoutBar : &item->window.rect, dc_->cursorX_, dc_->cursorY_ ) )
			return item;
	}
	return nullptr;
}

// Handles the mouse wheel and the scroll bar of a frame. Returns true when the key was used.
bool
UI_Utils::menu_Frame_HandleKey( menuDef_t *menu, int key, int down )
{
	if( key == K_MOUSE1 && !down && frameDrag_ )
	{
		frameDrag_ = nullptr;
		return true;
	}

	if( !down )
		return false;

	if( key == K_MWHEELUP || key == K_MWHEELDOWN )
	{
		itemDef_t *frame = menu_FrameAtPointer( menu, false );
		if( !frame )
			return false;
		frame->scrollFirst += key == K_MWHEELDOWN ? WHEEL_CHILDREN : -WHEEL_CHILDREN;
		return true;
	}

	if( key == K_MOUSE1 )
	{
		itemDef_t *frame = menu_FrameAtPointer( menu, true );
		if( !frame )
			return false;

		if( dc_->cursorY_ < frame->layoutThumb.y )
			frame->scrollFirst -= PAGE_CHILDREN;
		else if( dc_->cursorY_ >= frame->layoutThumb.y + frame->layoutThumb.h )
			frame->scrollFirst += PAGE_CHILDREN;
		else
			frameDrag_ = frame;
		return true;
	}
	return false;
}
