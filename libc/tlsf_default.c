/* tlsf_default.c -- v32_tlsf_default without --malloc=tlsf: malloc is not a v32_tlsf heap, so there is none.
 * Under --malloc=tlsf libv32tlsf-hosted.v32a defines it first and this member is not linked. */
#include <stddef.h>
#include <v32tlsf.h>

v32_tlsf *v32_tlsf_default(void)
{
    return NULL;
}
