CC ?= gcc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
SRCS = util.c tokenize.c preprocess.c type.c parse_expr.c parse_grammar.c parse_decl.c parse_init.c parse_stmt.c parse_atomic.c link.c gen.c objfile.c main.c
OBJS = $(SRCS:.c=.o)

v32cc: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) -lm

%.o: %.c v32cc.h parse.h
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) v32cc
