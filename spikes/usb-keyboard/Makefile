# Faina USB spike (#16): a separate test .nro, not part of the Faina app.
# Build: make (in the devkitPro image), test on PC: make test
.SUFFIXES:
.DEFAULT_GOAL := all

TARGET := faina-usb-spike
BUILD := build
SPIKE_VERSION ?= dev
APP_TITLE := Faina USB spike
APP_AUTHOR := Faina contributors
APP_VERSION := $(SPIKE_VERSION)

.PHONY: test clean
test:
	@mkdir -p $(BUILD)-pc
	$(HOSTCC) -std=c11 -Wall -Wextra -Werror -Iinclude source/typer.c tests/test_typer.c -o $(BUILD)-pc/test_typer
	./$(BUILD)-pc/test_typer
clean:
	rm -rf $(BUILD) $(BUILD)-pc $(TARGET).nro $(TARGET).elf $(TARGET).nacp $(TARGET).map
HOSTCC ?= cc

ifneq ($(filter-out test clean,$(or $(MAKECMDGOALS),all)),)
DEVKITPRO ?= /opt/devkitpro
TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS := -g -O2 -Wall -Wextra -Werror -std=gnu11 -ffunction-sections $(ARCH) $(INCLUDE) -D__SWITCH__ \
	-DSPIKE_VERSION=\"$(SPIKE_VERSION)\"
LDFLAGS = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS := -lnx

ifneq ($(BUILD),$(notdir $(CURDIR)))
export OUTPUT := $(CURDIR)/$(TARGET)
export TOPDIR := $(CURDIR)
export VPATH := $(CURDIR)/source
export DEPSDIR := $(CURDIR)/$(BUILD)
export OFILES := $(notdir $(patsubst %.c,%.o,$(wildcard source/*.c)))
export INCLUDE := -I$(CURDIR)/include -I$(LIBNX)/include
export LIBPATHS := -L$(LIBNX)/lib
export LD := $(CC)
export NROFLAGS := --icon=$(LIBNX)/default_icon.jpg --nacp=$(CURDIR)/$(TARGET).nacp
export APP_TITLE APP_AUTHOR APP_VERSION SPIKE_VERSION
.PHONY: all $(BUILD)
all: $(BUILD)
$(BUILD):
	@mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile
else
all: $(OUTPUT).nro
$(OUTPUT).nro: $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf: $(OFILES)
-include $(OFILES:.o=.d)
endif
endif
