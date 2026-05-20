.PHONY: all debug clean

default:
	make clean & make all
all:
	gcc -o wish wish.c -Wall

debug:
	gcc -g wish.c -o wish -Wall -Werror

clean:
	rm -f wish
