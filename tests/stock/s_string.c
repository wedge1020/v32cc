// stock dialect: the stock "string.h" built with v32cc must behave like the one built by `compile`
#include "string.h"

int[96] out;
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
    int[64] a;
    int[64] b;
    int[32] text = "Hello, World 42";
    int c;

    for( c = 0; c < 128; c += 7 )
    {
        put( b2i(isdigit(c)) + b2i(isxdigit(c)) * 2 + b2i(isalpha(c)) * 4 + b2i(isalphanum(c)) * 8
             + b2i(islower(c)) * 16 + b2i(isupper(c)) * 32 + b2i(isspace(c)) * 64 + b2i(isascii(c)) * 128 );
    }
    put( tolower('Q') );  put( tolower('q') );  put( tolower('5') );
    put( toupper('q') );  put( toupper('Q') );  put( toupper('#') );
    put( strlen(text) );
    put( strcmp(text, text) );
    strcpy( a, text );
    put( strcmp(a, text) );
    a[3] = 'X';
    put( sign(strcmp(a, text) < 0) );
    put( strncmp(a, text, 3) );
    put( sign(strncmp(a, text, 4) < 0) );
    strncpy( b, text, 5 );
    b[5] = 0;
    put( strlen(b) );
    strcat( b, text );
    put( strlen(b) );
    put( b[5] );
    strncat( b, text, 3 );
    put( strlen(b) );
    put( b[strlen(b)-1] );

    itoa( 0, a, 10 );             put( strlen(a) );  put( a[0] );
    itoa( 12345, a, 10 );         put( strlen(a) );  put( a[0] ); put( a[4] );
    itoa( -9876, a, 10 );         put( strlen(a) );  put( a[0] ); put( a[1] );
    itoa( 0x80000000, a, 10 );    put( strlen(a) );  put( a[10] );
    itoa( 255, a, 16 );           put( strlen(a) );  put( a[0] ); put( a[1] );
    itoa( 10, a, 2 );             put( strlen(a) );  put( a[0] ); put( a[3] );
    itoa( 5, a, 99 );             put( strlen(a) );
    ftoa( 3.25, a );              put( strlen(a) );  put( a[0] ); put( a[2] ); put( a[3] );
    ftoa( -0.5, a );              put( strlen(a) );  put( a[0] );
    ftoa( 100.0, a );             put( strlen(a) );
}
