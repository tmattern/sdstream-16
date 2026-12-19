CC ?= cc
PKG_CONFIG ?= pkg-config
SIMAVR_CFLAGS := $(shell $(PKG_CONFIG) --cflags simavr 2>/dev/null)
SIMAVR_LIBS := $(shell $(PKG_CONFIG) --libs simavr 2>/dev/null)
LIBELF_PREFIX := $(shell brew --prefix libelf 2>/dev/null)
ELF_FLAGS := $(if $(LIBELF_PREFIX),-L$(LIBELF_PREFIX)/lib,)
ifeq ($(SIMAVR_LIBS),)
SIMAVR_LIBS := -lsimavr
endif
CFLAGS ?= -O2 -Wall -Wextra -std=gnu11

all: sdstream-sim-16bit

sdstream-sim-16bit: src/runner.c src/sd_card.c src/sd_card.h src/schedule.h
	$(CC) $(CFLAGS) $(SIMAVR_CFLAGS) src/runner.c src/sd_card.c -o $@ $(SIMAVR_LIBS) $(ELF_FLAGS) -lelf

test:
	$(CC) -O2 -Wall -Wextra -Werror -std=gnu11 src/sd_card.c tests/test_card.c -o tests/test_card
	$(CC) -O2 -Wall -Wextra -Werror -std=gnu11 tests/test_schedule.c -o tests/test_schedule
	./tests/test_card
	./tests/test_schedule
	python3 -m unittest discover -s tests -p 'test_*.py' -v

firmware:
	arduino-cli compile --fqbn arduino:avr:pro:cpu=16MHzatmega328 --output-dir build firmware/word_fifo

card:
	mkdir -p results
	python3 tests/make_card.py --blocks 3 --card results/card.img --expected results/expected.bin

smoke:
	bash scripts/test.sh

stress:
	bash scripts/stress.sh

ff0:
	bash scripts/ff0.sh

check: test smoke stress

clean:
	rm -f sdstream-sim-16bit tests/test_card tests/test_schedule
	rm -rf build results/card.img results/expected.bin results/caseA.csv results/ff*.stdout results/ff*.stderr

.PHONY: all test firmware card smoke stress ff0 check clean
