CC = gcc
CFLAGS = -Wextra -Wall -Wunused

%.o: %.c
	${CC} ${CFLAGS} -c $< -o $@

.PHONY: clean
clean:
	rm -rf *.o 2>/dev/null
	rm test_planet 2>/dev/null