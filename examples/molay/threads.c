/* threads.c -- two threads counting words: needs pthread_create to work (it fails with EAGAIN on a first v32nix). */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

static pthread_mutex_t counter_lock = PTHREAD_MUTEX_INITIALIZER;
static int total_words;

void *count_words(void *f)
{
    char *name = f;
    pthread_mutex_lock(&counter_lock);
    total_words += name ? 1 : 0;
    pthread_mutex_unlock(&counter_lock);
    return NULL;
}

int main(int ac, char *av[])
{
    pthread_t t1, t2;
    if (ac != 3) {
        fprintf(stderr, "usage: %s file1 file2\n", av[0]);
        exit(1);
    }
    if (pthread_create(&t1, NULL, count_words, av[1]) || pthread_create(&t2, NULL, count_words, av[2])) {
        fprintf(stderr, "no threads here: counting in one\n");
        count_words(av[1]);
        count_words(av[2]);
    } else {
        pthread_join(t1, NULL);
        pthread_join(t2, NULL);
    }
    printf("%5d: total words\n", total_words);
    return 0;
}
