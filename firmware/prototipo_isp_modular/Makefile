CC=gcc
CFLAGS=-std=c11 -O2 -Wall -Wextra -pedantic
SRC=src/main.c src/image.c src/isp.c

all: isp
isp: $(SRC)
	$(CC) $(CFLAGS) -o isp $(SRC) -lm
clean:
	rm -f isp isp.exe
