ARCH ?= $(shell uname -m)
CLANG ?= clang
LLVM_STRIP ?= llvm-strip
BPFTOOL ?= bpftool
CXX ?= g++

BPF_CFLAGS := -g -O2 -target bpf -D__TARGET_ARCH_$(ARCH) \
              -I$(CURDIR)/include \
              -I/usr/include/$(shell uname -m)-linux-gnu

USER_CXXFLAGS := -std=c++17 -O2 -g -Wall -Wextra \
                 -I$(CURDIR)/include \
                 -I/usr/include/$(shell uname -m)-linux-gnu

USER_LDFLAGS := -lbpf -lelf -lz -lpthread

.PHONY: all clean

all: build/io_observer.bpf.o build/sagedb_observer

build:
	mkdir -p build

build/io_observer.bpf.o: kernel/io_observer.bpf.c | build
	$(CLANG) $(BPF_CFLAGS) -c $< -o $@
	$(LLVM_STRIP) -g $@
	$(BPFTOOL) gen skeleton $< > build/io_observer.skel.h 2>/dev/null || true

build/io_observer.o: user/io_observer.cpp | build
	$(CXX) $(USER_CXXFLAGS) -c $< -o $@

build/sagedb_observer: build/io_observer.o | build
	$(CXX) $(USER_CXXFLAGS) $< -o $@ $(USER_LDFLAGS)

clean:
	rm -rf build/
