TOPDIR ?= $(CURDIR)
export PREFIX := aarch64-none-elf-
APP_TITLE   := NewSX Overlay
APP_AUTHOR  := RBD-bwa (P747)
APP_VERSION := 1.0.0
NO_ICON     := 1
include $(DEVKITPRO)/libnx/switch_rules
export LD := $(CXX)

TARGET      := NewSX-ovl
BUILD       := build
SOURCES     := source
INCLUDES    := include libs/libtesla/include

APP_AUTHOR  := RBD-bwa (P747)
APP_VERSION := 1.0.0
NO_ICON     := 1

ARCH        := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS      := -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES) -D__SWITCH__ -I$(TOPDIR)/libs/libtesla/include -I$(LIBNX)/include
CXXFLAGS    := $(CFLAGS) -fno-exceptions -std=gnu++20
ASFLAGS     := -g $(ARCH)
LDFLAGS     := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -L$(LIBNX)/lib -Wl,-z,notext -Wl,-Map,$(notdir $*.map)

LIBS        := -lnx
LIBDIRS     := $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)

CPPFILES    := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
export OFILES     := $(CPPFILES:.cpp=.o)
export INCLUDE    := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                     $(foreach dir,$(LIBDIRS),-I$(dir)/include)
export LIBPATHS   := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

.PHONY: $(BUILD) clean all

all: $(BUILD)
	@mkdir -p out/switch/.overlays
	@cp $(TARGET).nro out/switch/.overlays/NewSX.ovl

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@rm -fr $(BUILD) $(TARGET).nro $(TARGET).elf $(TARGET).nacp out

else

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).nro: $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

endif
