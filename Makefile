QCC       ?= qcc
QNX_ARCH  ?= gcc_ntox86_64
CXX       ?= g++

STD_FLAGS := -std=c++17 -O3 -Wall -Wextra -Werror
QCC_FLAGS := -V$(QNX_ARCH) $(STD_FLAGS) -D__QNXNTO__

ifeq ($(OS),Windows_NT)
	EXE := .exe
	MKDIR_BUILD = if not exist build mkdir build
	RM_BUILD = if exist build rmdir /s /q build
else
	EXE :=
	MKDIR_BUILD = mkdir -p build
	RM_BUILD = rm -rf build
endif

HOST_BIN      := build/qnx_sched$(EXE)
HOST_TEST_BIN := build/qnx_sched_test$(EXE)
QNX_BIN       := build/qnx_sched_qnx8

.PHONY: all host qnx test clean

all: host

host: $(HOST_BIN)

$(HOST_BIN): src/qnx_sched.cpp src/qnx_sched.hpp
	$(MKDIR_BUILD)
	$(CXX) $(STD_FLAGS) src/qnx_sched.cpp -o $(HOST_BIN)

$(HOST_TEST_BIN): src/qnx_sched.cpp src/qnx_sched.hpp test/qnx_sched_test.cpp
	$(MKDIR_BUILD)
	$(CXX) $(STD_FLAGS) -DQNXSCHED_NO_MAIN src/qnx_sched.cpp test/qnx_sched_test.cpp -o $(HOST_TEST_BIN)

qnx: src/qnx_sched.cpp src/qnx_sched.hpp
	$(MKDIR_BUILD)
	$(QCC) $(QCC_FLAGS) src/qnx_sched.cpp -o $(QNX_BIN)

test: $(HOST_TEST_BIN)
	./$(HOST_TEST_BIN)

clean:
	$(RM_BUILD)
