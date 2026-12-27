PUBLIC ?= 1
# Le banc d'essai : le vrai code ARM de Console (memes sources, memes options, meme plan memoire que la mise a
# jour), ses pilotes remplaces par banc_arm.c, execute par une puce emulee (banc.c, Unicorn). Rien pour l'appareil.
#   make -C banc [PUBLIC=1]   # depuis firmware/ ; -> build/banc/banc et build/banc/console.elf
# OUTILS : le dossier d'arm-none-eabi-gcc ; U : le paquet python unicorn (pip install unicorn).
ROOT := ..
BOARD := 512m
REVERSE_LISTS := 1
SWAP_VOLUME := 0
include $(ROOT)/firmware/ap.mk
ifneq ($(shell python3 $(ROOT)/tools/langues.py),ok)
$(error tools/langues.py: see above)
endif
OUT := build/banc$(if $(filter 1,$(PUBLIC)),-public)
OUTILS ?= $(abspath $(ROOT)/../arm/gcc-14.2/bin)/
CC_ARM := $(OUTILS)arm-none-eabi-gcc
REMPLACES := panel_io_rknanoc emmc_rknanoc usb_msc_rknanoc usb_uac_rknanoc usb_probe_rknanoc usb_out_rknanoc \
  dac_cs43131 board_rknanoc clock_rknanoc bt_jieli rtc_pcf8563 fw_update bootguard bootcrumb watchdog modules cpuclk audio/audio
SRCS := $(filter-out $(foreach f,$(REMPLACES),%/$(f).c),$(AP_SRCS))
OBJS := $(patsubst %.c,$(OUT)/objs/%.o,$(SRCS)) $(OUT)/objs/banc/banc_arm.o $(OUT)/objs/banc/banc_bt.o
NOMMES := $(shell grep -oE '\*[a-z_0-9/]+\.o' $(ROOT)/$(AP_LDSCRIPT) | sed 's|.*[*/]||' | sort -u)
LTO_OBJS := $(foreach o,$(filter-out $(addprefix %/,$(NOMMES) banc_arm.o banc_bt.o),$(OBJS)),$(if $(findstring /lib_,$(o)),,$(o)))
FLAGS = $(patsubst -Ibuild%,-I$(ROOT)/build%,$(patsubst -Ifirmware%,-I$(ROOT)/firmware%,$(subst firmware/compat,$(ROOT)/firmware/compat,$(AP_CFLAGS))))
LD = $(patsubst firmware/%,$(ROOT)/firmware/%,$(AP_LDFLAGS)) -flto=auto -flto-partition=max -Os -ffunction-sections -fdata-sections
U ?= $(firstword $(wildcard $(ROOT)/../.venv/lib/python3*/site-packages/unicorn))

all: $(ROOT)/$(OUT)/banc $(ROOT)/$(OUT)/console.elf
$(addprefix $(ROOT)/,$(LTO_OBJS)): LTO := -flto
$(ROOT)/$(OUT)/objs/%.o: $(ROOT)/%.c
	@mkdir -p $(dir $@)
	$(CC_ARM) $(FLAGS) $(LTO) -c $< -o $@
$(ROOT)/$(OUT)/console.elf: $(addprefix $(ROOT)/,$(OBJS)) $(ROOT)/$(AP_LDSCRIPT)
	$(CC_ARM) $(LD) -Wl,--defsym=__ovl_abi=$$(cat $^ | cksum | cut -d' ' -f1) -Wl,-Map,$(ROOT)/$(OUT)/console.map $(filter %.o,$^) $(AP_LDLIBS) -o $@
	python3 $(ROOT)/tools/ovl_pack.py $@ $(addprefix --ovl ,$(AP_OVLS)) --out $(ROOT)/$(OUT) || { rm -f $@; exit 1; }
$(ROOT)/$(OUT)/banc: banc.c appel.h
	@mkdir -p $(dir $@)
	cc -O2 -Wall -DMONDE -I$(U)/include banc.c -L$(U)/lib -lunicorn.2 -Wl,-rpath,$(abspath $(U)/lib) -o $@
-include $(patsubst %.o,%.d,$(addprefix $(ROOT)/,$(OBJS)))
.PHONY: all
