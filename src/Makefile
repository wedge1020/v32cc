CC ?= gcc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
SRCS = util.c tokenize.c preprocess.c type.c parse_expr.c parse_grammar.c parse_decl.c parse_init.c parse_stmt.c parse_atomic.c link.c gen.c objfile.c main.c
OBJS = $(SRCS:.c=.o)

# the ISO C library for --hosted: libc/*.c compiled by v32cc itself, once per assembly syntax
LIBC_SRCS = $(wildcard ../libc/*.c)
LIBC_OBJS = $(patsubst ../libc/%.c,../lib/obj/%.v32o,$(LIBC_SRCS))
LIBC_STD_OBJS = $(patsubst ../libc/%.c,../lib/obj-std/%.v32o,$(LIBC_SRCS))
LIBC_HDRS = $(wildcard ../include/hosted/*.h) $(wildcard ../include/*.h)

all: v32cc libc

v32cc: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) -lm

%.o: %.c v32cc.h parse.h
	$(CC) $(CFLAGS) -c -o $@ $<

libc: ../lib/libc.v32a ../lib/libc-std.v32a

../lib/libc.v32a: $(LIBC_OBJS)
	./v32cc --archive -o $@ $^

../lib/libc-std.v32a: $(LIBC_STD_OBJS)
	./v32cc --archive -o $@ $^

../lib/obj/%.v32o: ../libc/%.c v32cc $(LIBC_HDRS)
	@mkdir -p ../lib/obj
	./v32cc -c --hosted --null 0 -w $< -o $@

../lib/obj-std/%.v32o: ../libc/%.c v32cc $(LIBC_HDRS)
	@mkdir -p ../lib/obj-std
	./v32cc -c --hosted --null 0 --standard -w $< -o $@

clean:
	rm -f $(OBJS) v32cc
	rm -rf ../lib
