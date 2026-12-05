TARGET_COMPILE ?= aarch64-linux-gnu-
KP_DIR ?= ./KernelPatch

CC = $(TARGET_COMPILE)gcc
LD = $(TARGET_COMPILE)ld

CFLAGS += -nostdinc -D__KERNEL__ -DAFX_KPM=1
CFLAGS += -fno-pic -fno-PIC -fno-pie -fno-stack-protector
CFLAGS += -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-exceptions -fno-builtin
CFLAGS += -O2 -Wall -Wextra

INCLUDE_DIRS := include patch/include linux/include linux/arch/arm64/include linux/tools/arch/arm64/include
INCLUDE_FLAGS := $(foreach dir,$(INCLUDE_DIRS),-I$(KP_DIR)/kernel/$(dir))

all: afx_killer.kpm

afx_killer.kpm: afx_killer_kpm.o
	$(CC) -r -o $@ $^

afx_killer_kpm.o: afx_killer_kpm.c
	$(CC) $(CFLAGS) $(INCLUDE_FLAGS) -Tafx_killer.lds -c -o $@ $<

clean:
	rm -f *.kpm *.o

.PHONY: all clean
