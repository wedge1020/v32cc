// stock dialect: "misc.h" (memory functions, malloc, rand) and "math.h" against the stock compiler
#include "misc.h"
#include "math.h"

int[40] out;
float[40] fout;
int n;
int nf;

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

void putf( float f )
{
    fout[nf] = f;
    ++nf;
}

void main( void )
{
    int[16] a;
    int[16] b;
    int* p;
    int* q;
    int* r;
    int i;
    float x;

    memset( a, 7, 16 );
    put( a[0] ); put( a[15] );
    for( i = 0; i < 16; ++i ) b[i] = i * 3;
    memcpy( a, b, 10 );
    put( a[9] ); put( a[10] );
    put( memcmp( a, b, 10 ) );
    put( b2i(memcmp( a, b, 16 ) != 0) );

    p = malloc( 10 );
    q = malloc( 20 );
    put( b2i((q - p) > 0) );
    for( i = 0; i < 10; ++i ) p[i] = i;
    free( p );
    r = malloc( 5 );
    put( b2i((r - p) == 0) );
    r = realloc( r, 40 );
    put( r[2] );
    free( q ); free( r );
    p = calloc( 4, 3 );
    put( p[0] + p[11] );
    free( p );
    srand( 12345 );
    put( rand() );  put( rand() );  put( rand() );
    srand( 1 );
    put( rand() );

    put( min( 3, -4 ) ); put( max( 3, -4 ) ); put( abs( -77 ) ); put( abs( 77 ) );
    putf( fmod( 7.5, 2.0 ) ); putf( fmin( 1.5, -2.5 ) ); putf( fmax( 1.5, -2.5 ) ); putf( fabs( -3.75 ) );
    putf( floor( 2.5 ) ); putf( floor( -2.5 ) ); putf( ceil( 2.25 ) ); putf( ceil( -2.25 ) );
    putf( round( 2.5 ) ); putf( round( -2.5 ) ); putf( round( 2.4 ) );
    x = 0.5;
    putf( sin( x ) ); putf( cos( x ) ); putf( tan( x ) ); putf( asin( x ) ); putf( acos( x ) ); putf( atan2( x, 0.25 ) );
    putf( sqrt( 2.0 ) ); putf( pow( 2.0, 10.0 ) ); putf( pow( 2.0, 0.5 ) ); putf( exp( 1.0 ) ); putf( log( 10.0 ) );
}
