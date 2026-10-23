// stock dialect: the hardware headers compile and their pure parts behave like the stock compiler's
#include "video.h"
#include "input.h"
#include "audio.h"
#include "memcard.h"
#include "time.h"
#include "string.h"

int[64] out;
int n;

int b2i( bool b )
{
    if( b )
      return 1;
    return 0;
}

int sign( int v )
{
    if( v < 0 )
      return -1;
    return 1;
}

void put( int v )
{
    out[n] = v;
    ++n;
}

void main( void )
{
    date_info d;
    time_info t;
    int dx; int dy;
    int c;

    c = make_color_rgb( 10, 20, 30 );
    put( c );
    put( get_color_red( c ) ); put( get_color_green( c ) ); put( get_color_blue( c ) ); put( get_color_alpha( c ) );
    put( make_color_rgba( 1, 2, 3, 4 ) );
    put( make_gray( 99 ) );

    select_texture( 3 );   put( get_selected_texture() );
    select_region( 5 );    put( get_selected_region() );
    define_region( 0, 0, 15, 15, 8, 8 );
    set_multiply_color( 0xFF336699 );  put( get_multiply_color() );
    set_drawing_point( 12, 34 );  get_drawing_point( &dx, &dy );  put( dx ); put( dy );
    set_blending_mode( 1 );  put( get_blending_mode() );
    clear_screen( 0xFF000000 );
    draw_region_at( 4, 4 );

    select_gamepad( 1 );  put( get_selected_gamepad() );
    put( b2i(gamepad_is_connected()) );
    gamepad_direction( &dx, &dy );  put( dx ); put( dy );
    put( gamepad_button_a() ); put( gamepad_left() );

    select_sound( 2 );  put( get_selected_sound() );
    select_channel( 3 );  put( get_selected_channel() );
    set_global_volume( 0.5 );  put( b2i(get_global_volume() == 0.5) );
    set_channel_volume( 0.25 );  set_channel_speed( 2.0 );  put( b2i(get_channel_speed( 3 ) == 2.0) );
    play_sound_in_channel( 2, 3 );  put( get_channel_state( 3 ) );
    stop_all_channels();

    put( b2i(card_is_connected()) );

    translate_date( 100, &d );
    translate_time( 3661, &t );
    put( t.hours ); put( t.minutes ); put( t.seconds );
    put( b2i(get_frame_counter() >= 0) );
    end_frame();
}
