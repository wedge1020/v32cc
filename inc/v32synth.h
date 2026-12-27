/* *****************************************************************************
*  v32synth.h -- V32SYNTH player for C: tone banks (#tone) on the SPU         *
*  --------------------------------------------------------------------------- *
*  V32SYNTH format 1 (doc/V32SYNTH.md of v32lua is the spec).  A program      *
*  with `#tone NAME "file.tone"` gets this header, the bank of that file as   *
*  `const int v32synth_bank_NAME[]`, and a `NAME_member` macro per           *
*  instrument, song and sfx of the file.  The compiler adds one wavetable    *
*  sound per waveform the file uses to the cartridge.                         *
*                                                                             *
*  Call synth_update() once per frame (before end_frame()): it steps every    *
*  voice's track, envelope and pitch and writes the SPU.  Voices are SPU      *
*  channels 4 to 15: 8 for music (synth_play), 4 for sound effects            *
*  (synth_sfx, in turn); channels 0 to 3 stay free for play_sound().         *
*                                                                             *
*    synth_play(NAME_song)        the song on the music voices                *
*    synth_sfx(NAME_sfx)          each channel of the sfx on the next sfx     *
*                                 voice                                       *
*    synth_stop(NAME_cue)         every voice that plays that song or sfx     *
*    synth_stop_music()           the music voices                            *
*    synth_playing(NAME_cue)      1 while any voice plays it                  *
*    synth_music_playing()        1 while the music voices play               *
*    synth_note(voice, NAME_instrument, note, frames, volume)                 *
*                                 one note on voice 1..12 (it leaves its      *
*                                 track); note 0 releases the voice; frames   *
*                                 0 holds it until the next; volume 0..15     *
*    synth_volume(level)          master volume 0..15 (15, the start: full)   *
*    synth_volume_music(level)    volume of voices 1..8 (the music), 0..15    *
*    synth_volume_sfx(level)      volume of voices 9..12 (the effects), 0..15 *
*                                                                             *
*  Written in the C that v32cc, v32c++ (both targets) and the stock compiler  *
*  all read: no pointer is compared with NULL (the stock NULL is -1), state   *
*  starts at zero, the SPU is written in asm blocks.  Keep the copies in      *
*  v32cc (inc/v32synth.h) and v32c++ (v32/synth.hpp) the same.                *
***************************************************************************** */

#ifndef V32SYNTH_H
#define V32SYNTH_H

#define V32SYNTH_FORMAT        1
#define V32SYNTH_VOICES        12
#define V32SYNTH_MUSIC_VOICES  8
#define V32SYNTH_FIRST_CHANNEL 4
#define V32SYNTH_INST_WORDS    20
/* heights known of a wave (every 4th of 256 samples); a volume step that is hidden if larger */
#define V32SYNTH_TAB_STEPS     64
#define V32SYNTH_STEP          0.03

/* a float stored in the int bank */
#define V32SYNTH_F(p, k) (*(const float *)((p) + (k)))

struct v32synth_voice
{
    int   ev;       /* next event (an address; 0: no track) */
    int   end;      /* the track's end */
    int   loop;     /* where it loops (0: it does not) */
    int   wait;     /* frames to the next event */
    int   gate;     /* frames to the release (0: none) */
    int   inst;     /* instrument record (an address) */
    int   note;
    float vol;      /* event volume 0..1 */
    int   stage;    /* 0 off  1 attack  2 decay  3 sustain  4 release */
    int   t;        /* frames in the stage */
    float level;
    float rel;      /* level at the release */
    int   age;      /* frames since the note-on */
    float slide;    /* semitones so far */
    int   quiet;
    int   owner;    /* the cue it plays (an address; 0: none) */
    int   start;    /* 1: the note's wave starts in the next voice frame */
    float from;     /* the attack's first level: what still sounded, as a part of this note */
    int   tab;      /* heights of the wave on the channel (an address; 0: a wave with jumps) */
};

struct v32synth_voice v32synth_voices[ V32SYNTH_VOICES ];
int v32synth_quiet;         /* 15 - master volume: 0 at the start */
int v32synth_quiet_music;   /* 15 - music volume (voices 1..8) */
int v32synth_quiet_sfx;     /* 15 - effects volume (voices 9..12) */
int   v32synth_sfx_next;    /* next sfx voice, 0..3 */

/* the voice's channel: stopped */
void v32synth_stop_channel( int channel )
{
    asm
    {
        "mov R0, {channel}"
        "out SPU_SelectedChannel, R0"
        "out SPU_Command, SPUCommand_StopSelectedChannel"
    }
}

/* the channel at the end of a note: a wave without jumps runs to the end of its period,
   a zero, and stops there by itself; any other is stopped */
void v32synth_end_channel( struct v32synth_voice *v, int channel )
{
    v->start = 0;
    if( v->tab == 0 )
    {
        v32synth_stop_channel( channel );
        return;
    }
    asm
    {
        "mov R0, {channel}"
        "out SPU_SelectedChannel, R0"
        "mov R0, 0"
        "out SPU_ChannelLoopEnabled, R0"
    }
}

/* what the selected channel does */
int v32synth_channel_playing()
{
    int r;
    asm
    {
        "in R0, SPU_ChannelState"
        "ieq R0, 0x42"
        "mov {r}, R0"
    }
    return r;
}

int v32synth_channel_position()
{
    int r;
    asm
    {
        "in R0, SPU_ChannelPosition"
        "mov {r}, R0"
    }
    return r;
}

float v32synth_channel_volume()
{
    float r;
    asm
    {
        "in R0, SPU_ChannelVolume"
        "mov {r}, R0"
    }
    return r;
}

/* how high the wave of the selected channel is; *up: 1 if it rises there */
float v32synth_height( const int *tab, float volume, int *up )
{
    int p = v32synth_channel_position();
    int i = p >> 2;
    float a;
    float b;
    if( i > V32SYNTH_TAB_STEPS - 1 )
        i = V32SYNTH_TAB_STEPS - 1;
    a = (float)tab[ i ];
    b = (float)tab[ i + 1 ];
    *up = 0;
    if( b >= a )
        *up = 1;
    return ( a + ( b - a ) * ( (float)( p - i * 4 ) * 0.25 ) ) * volume;
}

/* puts the selected channel where its wave is high at the volume amp, going the same way if it
   can, else the other way; the volume, which falls only so far that the wave's crest is as high
   if it is so nowhere. When the frame would then end high again, where the volume could hardly
   fall further, it goes a little faster (*speed), to the next place where the wave is low */
float v32synth_place( const int *tab, float high, float amp, int up, float *speed )
{
    int end;
    int crest;
    float want = high / amp;
    int i;
    int p = -1;
    int near = 0;
    int rises;
    float a = (float)tab[ 0 ] - want;
    float b;
    float d;
    float least = a;
    if( least < 0.0 )
        least = -least;
    for( i = 0; i < V32SYNTH_TAB_STEPS; i++ )
    {
        b = (float)tab[ i + 1 ] - want;
        if( a * b <= 0.0 && a != b )
        {
            rises = 0;
            if( b > a )
                rises = 1;
            if( rises == up )
            {
                p = i * 4 + (int)( 4.0 * ( a / ( a - b ) ) );
                break;
            }
            if( p < 0 )
                p = i * 4 + (int)( 4.0 * ( a / ( a - b ) ) );
        }
        d = b;
        if( d < 0.0 )
            d = -d;
        if( d < least )
        {
            least = d;
            near = i * 4 + 4;
        }
        a = b;
    }
    if( p < 0 )
    {
        p = near;
        crest = tab[ near >> 2 ];
        amp = amp * ( want / (float)crest );
        if( crest < 0 )
            crest = -crest;
        end = ( (int)( *speed * 735.0 + (float)near ) & 255 ) >> 2;
        if( tab[ end ] * 2 > crest || tab[ end ] * 2 < -crest )
        {
            i = 0;
            while( i < V32SYNTH_TAB_STEPS
                   && ( tab[ ( end + i ) & 63 ] * 3 > crest || tab[ ( end + i ) & 63 ] * 3 < -crest ) )
                i++;
            *speed = *speed + (float)( i * 4 ) / 735.0;
        }
    }
    asm
    {
        "mov R0, {p}"
        "out SPU_ChannelPosition, R0"
    }
    return amp;
}

/* level x the volumes of the instrument, the note, everything, the group and the voice */
float v32synth_amp( struct v32synth_voice *v, const int *in, int channel, float level )
{
    float amp = level * V32SYNTH_F( in, 1 ) * v->vol * ( (float)( 15 - v32synth_quiet ) / 15.0 );
    if( channel < V32SYNTH_FIRST_CHANNEL + V32SYNTH_MUSIC_VOICES )
        amp = amp * ( (float)( 15 - v32synth_quiet_music ) / 15.0 );
    else
        amp = amp * ( (float)( 15 - v32synth_quiet_sfx ) / 15.0 );
    return amp * ( (float)( 15 - v->quiet ) / 15.0 );
}

/* a sounding note goes to its release */
void v32synth_release( struct v32synth_voice *v )
{
    if( v->stage >= 1 && v->stage <= 3 )
    {
        v->rel = v->level;
        v->stage = 4;
        v->t = 0;
    }
}

/* no track, no note, channel stopped */
void v32synth_silence( struct v32synth_voice *v, int channel )
{
    v->ev = 0;
    v->gate = 0;
    v->stage = 0;
    v->owner = 0;
    v32synth_end_channel( v, channel );
}

/* w0: note | volume << 16 (an event word); in: the instrument record. The wave starts in the
   voice's next frame, and what sounds on the channel goes on until then */
void v32synth_note_on( struct v32synth_voice *v, const int *in, int w0 )
{
    v->note = w0 & 255;
    v->inst = (int)in;
    v->vol = (float)( ( w0 >> 16 ) & 255 ) / 15.0;
    v->stage = 1;
    v->t = 0;
    v->level = 0.0;
    v->age = 0;
    v->slide = 0.0;
    v->start = 1;
}

/* STOP, the wave looped (PLAY takes the loop from the sound), ASSIGN, PLAY */
void v32synth_start_wave( const int *in )
{
    int sound = in[ 0 ];
    int loop_end = in[ 19 ] & 65535;
    asm
    {
        "out SPU_Command, SPUCommand_StopSelectedChannel"
        "mov R0, {sound}"
        "out SPU_SelectedSound, R0"
        "mov R1, 1"
        "out SPU_SoundPlayWithLoop, R1"
        "mov R1, 0"
        "out SPU_SoundLoopStart, R1"
        "mov R1, {loop_end}"
        "out SPU_SoundLoopEnd, R1"
        "out SPU_ChannelAssignedSound, R0"
        "out SPU_Command, SPUCommand_PlaySelectedChannel"
    }
}

/* speed of A4 x 2 ^ ((semitones - 69) / 12) */
float v32synth_speed( float semi, float a4 )
{
    float r;
    asm
    {
        "mov R0, {semi}"
        "fsub R0, 69.0"
        "fmul R0, 0.083333336"
        "mov R1, 2.0"
        "pow R1, R0"
        "mov R0, {a4}"
        "fmul R1, R0"
        "mov {r}, R1"
    }
    return r;
}

float v32synth_sin( float x )
{
    float r;
    asm
    {
        "mov R0, {x}"
        "sin R0"
        "mov {r}, R0"
    }
    return r;
}

/* one frame of a voice: envelope and pitch, written to the SPU */
void v32synth_voice_frame( struct v32synth_voice *v, int channel )
{
    const int *in;
    float semi;
    float speed;
    float amp;
    float high = 0.0;
    float was;
    int up = 1;
    int n;
    if( v->stage == 0 )
        return;
    in = (const int *)v->inst;
    asm
    {
        "mov R0, {channel}"
        "out SPU_SelectedChannel, R0"
    }
    if( v->start )
    {
        v->from = 0.0;
        if( v->tab != 0 && ( in[ 19 ] >> 16 ) != 0 && v32synth_channel_playing() )
        {
            was = v32synth_channel_volume();
            high = v32synth_height( (const int *)v->tab, was, &up );
            amp = v32synth_amp( v, in, channel, 1.0 );
            if( amp > 0.0001 )
                v->from = was / amp;
            if( v->from > 1.0 )
                v->from = 1.0;
        }
    }
    if( v->stage == 1 )
    {
        if( v->t >= in[ 2 ] )
        {
            v->stage = 2;
            v->t = 0;
        }
        else
            v->level = v->from + ( 1.0 - v->from ) * ( (float)v->t / (float)in[ 2 ] );
    }
    if( v->stage == 2 )
    {
        if( v->t >= in[ 3 ] )
        {
            v->level = V32SYNTH_F( in, 4 );
            if( v->level <= 0.0 )
            {
                v->stage = 0;
                v32synth_end_channel( v, channel );
                return;
            }
            v->stage = 3;
        }
        else
            v->level = 1.0 - ( 1.0 - V32SYNTH_F( in, 4 ) ) * (float)v->t / (float)in[ 3 ];
    }
    else if( v->stage == 3 )
        v->level = V32SYNTH_F( in, 4 );
    else if( v->stage == 4 )
    {
        if( v->t >= in[ 5 ] )
        {
            v->stage = 0;
            v32synth_end_channel( v, channel );
            return;
        }
        v->level = v->rel * ( 1.0 - (float)v->t / (float)in[ 5 ] );
    }
    v->t = v->t + 1;

    /* pitch in semitones: (fixed note or note) + detune + slide + arpeggio + vibrato */
    n = in[ 10 ];
    if( n < 0 )
        n = v->note;
    semi = (float)n + V32SYNTH_F( in, 17 ) + v->slide;
    if( in[ 11 ] > 0 )
        semi = semi + (float)in[ 13 + ( v->age / in[ 12 ] ) % in[ 11 ] ];
    if( V32SYNTH_F( in, 6 ) != 0.0 && v->age >= in[ 8 ] )
        semi = semi + V32SYNTH_F( in, 6 ) * v32synth_sin( V32SYNTH_F( in, 7 ) * (float)( v->age - in[ 8 ] ) );
    v->slide = v->slide + V32SYNTH_F( in, 9 );
    v->age = v->age + 1;
    speed = v32synth_speed( semi, V32SYNTH_F( in, 18 ) );
    amp = v32synth_amp( v, in, channel, v->level );
    /* a wave starts, or goes on after a large step of the volume, where it is as high as what
       was heard last: a jump there is a click */
    if( v->start )
    {
        v->start = 0;
        v32synth_start_wave( in );
        v->tab = 0;
        n = in[ 19 ] >> 16;
        if( n != 0 )
        {
            v->tab = (int)( in + n );
            if( amp > 0.0001 )
                amp = v32synth_place( (const int *)v->tab, high, amp, up, &speed );
        }
    }
    else if( v->tab != 0 && amp > 0.0001 )
    {
        was = v32synth_channel_volume();
        if( amp - was > V32SYNTH_STEP || was - amp > V32SYNTH_STEP )
        {
            high = v32synth_height( (const int *)v->tab, was, &up );
            amp = v32synth_place( (const int *)v->tab, high, amp, up, &speed );
        }
    }
    asm
    {
        "mov R0, {speed}"
        "out SPU_ChannelSpeed, R0"
        "mov R0, {amp}"
        "out SPU_ChannelVolume, R0"
    }
}

/* one frame of a voice's track: the release gate, then the events due */
void v32synth_track_frame( struct v32synth_voice *v )
{
    const int *e;
    const int *bank;
    int w1;
    if( v->gate > 0 )
    {
        v->gate = v->gate - 1;
        if( v->gate == 0 )
            v32synth_release( v );
    }
    if( v->ev == 0 )
        return;
    while( v->wait == 0 )
    {
        if( v->ev >= v->end )
        {
            if( v->loop != 0 && v->loop < v->end )
                v->ev = v->loop;
            else
            {
                v->ev = 0;              /* the track is over, and so is its note */
                v32synth_release( v );
                return;
            }
        }
        e = (const int *)v->ev;
        v->ev = v->ev + 2;
        w1 = e[ 1 ];
        v->wait = w1 & 65535;
        v->gate = ( w1 >> 16 ) & 65535;
        if( ( e[ 0 ] & 255 ) == 0 )
            v32synth_release( v );
        else
        {
            bank = (const int *)v->owner;
            bank = bank - bank[ 0 ];
            v32synth_note_on( v, bank + bank[ 2 ] + ( ( e[ 0 ] >> 8 ) & 255 ) * V32SYNTH_INST_WORDS, e[ 0 ] );
        }
    }
    v->wait = v->wait - 1;
}

/* the channels of a cue onto count voices from first (voices past its channels go quiet) */
void v32synth_start( const int *cue, int first, int count, int from_channel )
{
    int i;
    int k;
    struct v32synth_voice *v;
    for( i = 0; i < count; i++ )
    {
        v = &v32synth_voices[ first + i ];
        v32synth_silence( v, V32SYNTH_FIRST_CHANNEL + first + i );
        k = from_channel + i;
        if( k < cue[ 1 ] && cue[ 3 + k * 3 ] != 0 )
        {
            v->ev = (int)( cue + cue[ 3 + k * 3 ] );
            v->end = (int)( cue + cue[ 4 + k * 3 ] );
            v->loop = 0;
            if( cue[ 5 + k * 3 ] != 0 )
                v->loop = (int)( cue + cue[ 5 + k * 3 ] );
            v->wait = 0;
            v->owner = (int)cue;
        }
    }
}

/* ---------------------------------------------------------------------------
   The program's calls
   --------------------------------------------------------------------------- */

void synth_update()
{
    int i;
    struct v32synth_voice *v;
    for( i = 0; i < V32SYNTH_VOICES; i++ )
    {
        v = &v32synth_voices[ i ];
        if( v->ev == 0 && v->gate == 0 && v->stage == 0 )
            continue;                       // an idle voice costs one test
        v32synth_track_frame( v );
        v32synth_voice_frame( v, V32SYNTH_FIRST_CHANNEL + i );
    }
}

void synth_play( const int *cue )
{
    v32synth_start( cue, 0, V32SYNTH_MUSIC_VOICES, 0 );
}

void synth_sfx( const int *cue )
{
    int k;
    for( k = 0; k < cue[ 1 ]; k++ )
    {
        v32synth_start( cue, V32SYNTH_MUSIC_VOICES + v32synth_sfx_next, 1, k );
        v32synth_sfx_next = v32synth_sfx_next + 1;
        if( v32synth_sfx_next >= V32SYNTH_VOICES - V32SYNTH_MUSIC_VOICES )
            v32synth_sfx_next = 0;
    }
}

void synth_stop( const int *cue )
{
    int i;
    for( i = 0; i < V32SYNTH_VOICES; i++ )
        if( v32synth_voices[ i ].owner == (int)cue )
            v32synth_silence( &v32synth_voices[ i ], V32SYNTH_FIRST_CHANNEL + i );
}

void synth_stop_music()
{
    int i;
    for( i = 0; i < V32SYNTH_MUSIC_VOICES; i++ )
        v32synth_silence( &v32synth_voices[ i ], V32SYNTH_FIRST_CHANNEL + i );
}

int synth_playing( const int *cue )
{
    int i;
    for( i = 0; i < V32SYNTH_VOICES; i++ )
        if( v32synth_voices[ i ].owner == (int)cue && ( v32synth_voices[ i ].ev != 0 || v32synth_voices[ i ].stage != 0 ) )
            return 1;
    return 0;
}

int synth_music_playing()
{
    int i;
    for( i = 0; i < V32SYNTH_MUSIC_VOICES; i++ )
        if( v32synth_voices[ i ].ev != 0 || v32synth_voices[ i ].stage != 0 )
            return 1;
    return 0;
}

/* inst: NAME_instrument (an instrument of a tone bank) */
void synth_note( int voice, const int *inst, int note, int frames, int volume )
{
    struct v32synth_voice *v;
    if( voice < 1 || voice > V32SYNTH_VOICES )
        return;
    v = &v32synth_voices[ voice - 1 ];
    v->ev = 0;                      /* it leaves its track */
    v->owner = 0;
    if( note < 1 )
    {
        v32synth_release( v );
        return;
    }
    if( note > 127 )
        return;
    if( volume < 0 )
        volume = 0;
    if( volume > 15 )
        volume = 15;
    v32synth_note_on( v, inst, note | ( volume << 16 ) );
    if( frames < 0 )
        frames = 0;
    v->gate = frames;
    v->wait = 0;
}

void synth_volume( int level )
{
    if( level < 0 )
        level = 0;
    if( level > 15 )
        level = 15;
    v32synth_quiet = 15 - level;
}

void synth_volume_music( int level )
{
    if( level < 0 )
        level = 0;
    if( level > 15 )
        level = 15;
    v32synth_quiet_music = 15 - level;
}

void synth_volume_sfx( int level )
{
    if( level < 0 )
        level = 0;
    if( level > 15 )
        level = 15;
    v32synth_quiet_sfx = 15 - level;
}

void synth_volume_voice( int voice, int level )
{
    if( voice < 1 || voice > V32SYNTH_VOICES )
        return;
    if( level < 0 )
        level = 0;
    if( level > 15 )
        level = 15;
    v32synth_voices[ voice - 1 ].quiet = 15 - level;
}

#endif
