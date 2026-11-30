CC = gcc
all:
	$(CC) -O2 rakhsh.c -o rak -lm
install: all
	sudo cp rak /usr/local/bin/rak
clean:
	rm -f rak
