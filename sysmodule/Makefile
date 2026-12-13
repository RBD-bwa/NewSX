TOPDIR ?= $(CURDIR)
export PREFIX := aarch64-none-elf-
include $(DEVKITPRO)/libnx/switch_rules
export PORTLIBS := $(DEVKITPRO)/portlibs/switch
LIBDIRS     := $(PORTLIBS) $(LIBNX)
export LD := $(CXX)


TARGET      := NewSX-sys
BUILD       := build
SOURCES     := source
INCLUDES    := include

TITLE_ID    := 420000000007E51E
export APP_JSON := $(TOPDIR)/config.json
APP_TITLE   := NewSX Background
APP_AUTHOR  := RBD-bwa (P747)
APP_VERSION := 1.0.0

ARCH        := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS      := -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES) -D__SWITCH__ -I$(DEVKITPRO)/portlibs/switch/include -I$(LIBNX)/include
CXXFLAGS    := $(CFLAGS) -fno-rtti -fno-exceptions -std=gnu++17
ASFLAGS     := -g $(ARCH)
LDFLAGS     := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -L$(PORTLIBS)/lib -L$(LIBNX)/lib -Wl,-Map,$(notdir $*.map)

LIBS        := `$(PORTLIBS)/bin/aarch64-none-elf-pkg-config --libs libcurl` -lnx
LIBDIRS     := $(PORTLIBS) $(LIBNX)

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
	@mkdir -p out/atmosphere/contents/$(TITLE_ID)/flags
	@cp $(TARGET).nsp out/atmosphere/contents/$(TITLE_ID)/exefs.nsp
	@cp toolbox.json out/atmosphere/contents/$(TITLE_ID)/toolbox.json
	@touch out/atmosphere/contents/$(TITLE_ID)/flags/boot2.flag

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@rm -fr $(BUILD) $(TARGET).nsp $(TARGET).elf out

else

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).nsp: $(OUTPUT).elf $(OUTPUT).npdm
$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

endif
