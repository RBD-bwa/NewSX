.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

TARGET      := NewSX-sys
BUILD       := build
SOURCES     := source
INCLUDES    := include
TITLE_ID    := 420000000007E51E
export APP_JSON := $(TOPDIR)/config.json

ARCH        := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS      := -g -Wall -O2 -ffunction-sections $(ARCH) $(DEFINES)
CFLAGS      += $(INCLUDE) -D__SWITCH__
CXXFLAGS    := $(CFLAGS) -fno-rtti -fno-exceptions
ASFLAGS     := -g $(ARCH)
LDFLAGS     = -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)

LIBS        := -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -lz -lnx
LIBDIRS     := $(PORTLIBS) $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)

CFILES      := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES    := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
export OFILES   := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o)
export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) $(foreach dir,$(LIBDIRS),-I$(dir)/include)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export LD       := $(CXX)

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
	@rm -fr $(BUILD) out $(TARGET).elf $(TARGET).nsp $(TARGET).npdm

else

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).nsp: $(OUTPUT).elf $(OUTPUT).npdm
$(OUTPUT).elf: $(OFILES)

-include $(DEPENDS)

endif
