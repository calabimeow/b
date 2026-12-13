CC = gcc
CFLAGS = -O2 -Wall -Wextra -pedantic -std=c89

all: example
	$(CC) $(CFLAGS) b.c -o b

example:
	./b example.b -o example.exe
	./example
