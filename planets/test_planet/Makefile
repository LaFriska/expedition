CC = gcc
CFLAGS = -Wextra -Wall -Wunused -g

%.o: %.c
	${CC} ${CFLAGS} -c $< -o $@

test_planet: test_planet.o
	${CC} test_planet.o -o $@

.PHONY: clean
clean:
	rm -rf *.o 2>/dev/null
	rm test_planet 2>/dev/null